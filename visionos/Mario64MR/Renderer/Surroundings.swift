import CompositorServices
import Metal
import simd

/// What your room gives way to as you turn the Digital Crown (the immersive space's progressive immersion): a scene
/// all round you, drawn behind everything else, only where the system's immersion mask lets it (its render
/// context's stencil). Each eye is drawn in a pass of its own before; this is one more pass over both (the layered
/// layout), the last before the drawable is presented, which the render context ends.
///
/// For now a stand-in: a ground at your feet and a sky round you, to try the Digital Crown with.
final class Surroundings {
    /// What the shaders take: each eye's view projection, and the scene into the room
    private struct Eyes {
        var viewProjection: (simd_float4x4, simd_float4x4)
        var roomFromScene: simd_float4x4
    }

    private let device: MTLDevice
    private let pipeline: MTLRenderPipelineState
    private let depthStencil: MTLDepthStencilState
    private let vertices: MTLBuffer
    private let vertexCount: Int
    /// The views one draw reaches (vertex amplification)
    private let amplification: Int
    private var stencil: MTLTexture?
    /// (once, the first frame it's drawn: what the layer and the render context are)
    private var logged = false

    init?(device: MTLDevice, library: MTLLibrary, colorFormat: MTLPixelFormat, depthFormat: MTLPixelFormat,
          stencilFormat: MTLPixelFormat) {
        let d = MTLRenderPipelineDescriptor()
        d.vertexFunction = library.makeFunction(name: "surroundings_vertex")
        d.fragmentFunction = library.makeFunction(name: "surroundings_fragment")
        d.colorAttachments[0].pixelFormat = colorFormat
        d.depthAttachmentPixelFormat = depthFormat
        d.stencilAttachmentPixelFormat = stencilFormat
        d.rasterSampleCount = 1
        d.inputPrimitiveTopology = .triangle
        // (both eyes in one pass; one where that's all there is, as in the simulator, which has one view)
        let amplification = device.supportsVertexAmplificationCount(2) ? 2 : 1
        d.maxVertexAmplificationCount = amplification
        // Behind what's there: what's drawn covers it by its alpha (premultiplied), and it shows through the rest
        let c = d.colorAttachments[0]!
        c.isBlendingEnabled = true
        c.sourceRGBBlendFactor = .oneMinusDestinationAlpha
        c.destinationRGBBlendFactor = .one
        c.sourceAlphaBlendFactor = .oneMinusDestinationAlpha
        c.destinationAlphaBlendFactor = .one
        let s = MTLDepthStencilDescriptor()
        s.depthCompareFunction = .greater  // (reversed depth: nearer is more; nothing drawn, 0)
        s.isDepthWriteEnabled = true
        let stencilTest = MTLStencilDescriptor()
        stencilTest.stencilCompareFunction = .equal  // (only where the immersion mask is: Self.maskValue)
        s.frontFaceStencil = stencilTest
        s.backFaceStencil = stencilTest
        let mesh = Self.standIn()
        guard let pipeline = try? device.makeRenderPipelineState(descriptor: d),
              let depthStencil = device.makeDepthStencilState(descriptor: s),
              let vertices = device.makeBuffer(bytes: mesh, length: MemoryLayout<Float>.stride * mesh.count)
        else { return nil }
        (self.device, self.pipeline, self.depthStencil, self.vertices) = (device, pipeline, depthStencil, vertices)
        self.amplification = amplification
        vertexCount = mesh.count / 6
    }

    private static let maskValue: UInt32 = 1

    /// The last pass of a drawable, over both eyes: the immersion mask into the stencil, the surroundings where it
    /// is, then the render context's own (its fade at the mask's edge), which ends it. False, it wasn't drawn (the
    /// layer isn't layered, or has no render context): the drawable's views are as they were.
    @discardableResult
    func encode(_ drawable: LayerRenderer.Drawable, layer: LayerRenderer, commands: MTLCommandBuffer,
                head: simd_float4x4, immersion: Float) -> Bool {
        let configuration = layer.configuration
        let stencilFormat = configuration.drawableRenderContextStencilFormat
        guard configuration.layout == .layered, stencilFormat != .invalid,
              let color = drawable.colorTextures.first, let depth = drawable.depthTextures.first,
              // (a depth and stencil format: the drawable's depth is the stencil too; a stencil alone, one of ours)
              let stencil = depth.pixelFormat == stencilFormat ? depth : stencilTexture(like: color, format: stencilFormat)
        else { return false }
        let views = drawable.views
        let context = drawable.addRenderContext(commandBuffer: commands)
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = color
        pass.colorAttachments[0].loadAction = .load
        pass.colorAttachments[0].storeAction = .store
        pass.depthAttachment.texture = depth
        pass.depthAttachment.loadAction = .load
        pass.depthAttachment.storeAction = .store
        pass.stencilAttachment.texture = stencil
        pass.stencilAttachment.loadAction = .clear
        pass.stencilAttachment.clearStencil = 0
        pass.stencilAttachment.storeAction = .dontCare
        pass.renderTargetArrayLength = views.count
        if configuration.isFoveationEnabled, let map = drawable.rasterizationRateMaps.first {
            pass.rasterizationRateMap = map
        }
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return false }
        if !logged {
            logged = true
            ImmersiveRenderer.log.info("Surroundings: \(views.count) views, \(color.width)×\(color.height)×\(color.arrayLength), immersion \(immersion)")
        }
        context.drawMaskOnStencilAttachment(commandEncoder: encoder, value: UInt8(Self.maskValue))
        // (the mask's pass changed the encoder's depth, stencil, viewports and amplification: ours again)
        encoder.setViewports(views.map(\.textureMap.viewport))
        var mappings = views.indices.map {
            MTLVertexAmplificationViewMapping(viewportArrayIndexOffset: UInt32($0),
                                              renderTargetArrayIndexOffset: UInt32(views[$0].textureMap.sliceIndex))
        }
        guard views.count <= amplification else {  // (more views than one draw reaches: the mask alone)
            context.endEncoding(commandEncoder: encoder)
            return true
        }
        encoder.setVertexAmplificationCount(views.count, viewMappings: &mappings)
        encoder.setRenderPipelineState(pipeline)
        encoder.setDepthStencilState(depthStencil)
        encoder.setStencilReferenceValue(Self.maskValue)
        encoder.setCullMode(.none)
        func viewProjection(_ i: Int) -> simd_float4x4 {
            let i = min(i, views.count - 1)
            return drawable.computeProjection(viewIndex: i) * (head * views[i].transform).inverse
        }
        var eyes = Eyes(viewProjection: (viewProjection(0), viewProjection(1)), roomFromScene: matrix_identity_float4x4)
        encoder.setVertexBuffer(vertices, offset: 0, index: 0)
        encoder.setVertexBytes(&eyes, length: MemoryLayout<Eyes>.stride, index: 1)
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: vertexCount)
        context.endEncoding(commandEncoder: encoder)
        return true
    }

    /// The stencil the immersion mask is drawn into: one slice an eye, the drawable's size
    private func stencilTexture(like color: MTLTexture, format: MTLPixelFormat) -> MTLTexture? {
        if let s = stencil, s.width == color.width, s.height == color.height, s.arrayLength == color.arrayLength,
           s.pixelFormat == format { return s }
        let d = MTLTextureDescriptor()
        d.textureType = color.textureType
        d.pixelFormat = format
        d.width = color.width
        d.height = color.height
        d.arrayLength = color.arrayLength
        d.usage = .renderTarget
        d.storageMode = .private
        stencil = device.makeTexture(descriptor: d)
        return stencil
    }

    /// The stand-in: a sky dome 60 m round (light at the horizon, deeper blue above) over a ground 40 m round, in
    /// rings of two greens; triangles of position (metres, the room's floor at 0) and linear colour, 6 floats each
    private static func standIn() -> [Float] {
        var out: [Float] = []
        func add(_ p: SIMD3<Float>, _ c: SIMD3<Float>) { out += [p.x, p.y, p.z, c.x, c.y, c.z] }
        let segments = 64
        // The sky: rings from just below the horizon to the top
        let radius: Float = 60, rings = 16
        func sky(_ ring: Int, _ seg: Int) -> (SIMD3<Float>, SIMD3<Float>) {
            let pitch = -0.1 + Float(ring) / Float(rings) * (Float.pi / 2 + 0.1)
            let yaw = Float(seg) / Float(segments) * 2 * .pi
            let p = SIMD3(cos(pitch) * cos(yaw), sin(pitch), cos(pitch) * sin(yaw)) * radius
            let t = max(sin(pitch), 0)
            let c = simd_mix(SIMD3<Float>(0.62, 0.78, 0.95), SIMD3<Float>(0.08, 0.25, 0.75), SIMD3(repeating: t))
            return (p, c)
        }
        for ring in 0..<rings {
            for seg in 0..<segments {
                let a = sky(ring, seg), b = sky(ring, seg + 1), c = sky(ring + 1, seg), d = sky(ring + 1, seg + 1)
                add(a.0, a.1); add(b.0, b.1); add(c.0, c.1)
                add(b.0, b.1); add(d.0, d.1); add(c.0, c.1)
            }
        }
        // The ground: rings 2 m wide, alternately light and dark green
        let ground: Float = 40, width: Float = 2
        for ring in 0..<Int(ground / width) {
            let r0 = Float(ring) * width, r1 = r0 + width
            let c = ring % 2 == 0 ? SIMD3<Float>(0.10, 0.45, 0.08) : SIMD3<Float>(0.16, 0.58, 0.12)
            for seg in 0..<segments {
                let y0 = Float(seg) / Float(segments) * 2 * .pi, y1 = Float(seg + 1) / Float(segments) * 2 * .pi
                let a = SIMD3(cos(y0) * r0, 0, sin(y0) * r0), b = SIMD3(cos(y1) * r0, 0, sin(y1) * r0)
                let e = SIMD3(cos(y0) * r1, 0, sin(y0) * r1), f = SIMD3(cos(y1) * r1, 0, sin(y1) * r1)
                add(a, c); add(b, c); add(e, c)
                add(b, c); add(f, c); add(e, c)
            }
        }
        return out
    }
}
