import CompositorServices
import Metal
import simd

/// What your room gives way to as you turn the Digital Crown (the immersive space's progressive immersion): one of
/// the game's courses all round you (Options › Graphics › Surroundings: Scenery), drawn behind everything else, only
/// where the system's immersion mask lets it (its render context's stencil).
/// - The course is drawn as the game's draws are (GameRenderer.encodeScenery), both eyes at once (the layered
///   layout, vertex amplification), into a picture of its own: its own depth, so its hills cover what's beyond them
///   whatever is drawn in the room.
/// - Then the drawable's last pass, over both eyes: the immersion mask into the stencil, the picture laid behind
///   what the eyes' passes drew where it is (what's drawn covers it by its alpha), its depth where nothing was drawn
///   (for the compositor), and the render context's own (its fade at the mask's edge), which ends it.
/// - You stand where the level starts Mario, on the ground there, at your feet where you were when it first showed,
///   facing the way he does; its sky round your head, beyond everything.
/// Until the game has drawn a course, a stand-in: a ground at your feet and a sky round you.
final class Surroundings {
    /// What the stand-in's shaders take: each eye's view projection, and the scene into the room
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
    /// The course's drawing (its own pipelines: both eyes at once, into `picture`)
    private let course: GameRenderer
    private let laidPipeline: MTLRenderPipelineState
    private let laidDepthPipeline: MTLRenderPipelineState
    private let laidState: MTLDepthStencilState
    private let laidDepthState: MTLDepthStencilState
    /// The course's picture: colour and depth, the drawable's size and slices
    private var picture: (color: MTLTexture, depth: MTLTexture)?
    /// Where the course stands in the room (its spot at your feet, facing the way it does), for the course shown
    private var placed: (index: Int32, roomFromWorld: simd_float4x4, turn: simd_float4x4)?

    init?(device: MTLDevice, library: MTLLibrary, frames: GameFrames, colorFormat: MTLPixelFormat,
          depthFormat: MTLPixelFormat, stencilFormat: MTLPixelFormat) {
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
        // The course's picture laid behind: its colour (under, as the stand-in), then its depth where none was
        let laid = d.copy() as! MTLRenderPipelineDescriptor
        laid.vertexFunction = library.makeFunction(name: "scenery_laid_vertex")
        laid.fragmentFunction = library.makeFunction(name: "scenery_laid_fragment")
        let laidDepth = laid.copy() as! MTLRenderPipelineDescriptor
        laidDepth.fragmentFunction = library.makeFunction(name: "scenery_depth_fragment")
        laidDepth.colorAttachments[0].isBlendingEnabled = false
        laidDepth.colorAttachments[0].writeMask = []
        let over = MTLDepthStencilDescriptor()
        over.depthCompareFunction = .always
        over.frontFaceStencil = stencilTest
        over.backFaceStencil = stencilTest
        let mesh = Self.standIn()
        let target = GameRenderer.Target(colorFormat: colorFormat, depthFormat: .depth32Float, room: true,
                                         amplification: amplification)
        guard let pipeline = try? device.makeRenderPipelineState(descriptor: d),
              let depthStencil = device.makeDepthStencilState(descriptor: s),
              let laidPipeline = try? device.makeRenderPipelineState(descriptor: laid),
              let laidDepthPipeline = try? device.makeRenderPipelineState(descriptor: laidDepth),
              let laidState = device.makeDepthStencilState(descriptor: over),
              let vertices = device.makeBuffer(bytes: mesh, length: MemoryLayout<Float>.stride * mesh.count),
              let course = GameRenderer(device: device, frames: frames, target: target)
        else { return nil }
        (self.device, self.pipeline, self.depthStencil, self.vertices) = (device, pipeline, depthStencil, vertices)
        (self.laidPipeline, self.laidDepthPipeline, self.laidState, self.course) =
            (laidPipeline, laidDepthPipeline, laidState, course)
        laidDepthState = depthStencil
        self.amplification = amplification
        vertexCount = mesh.count / 6
    }

    private static let maskValue: UInt32 = 1

    /// The last pass of a drawable, over both eyes: the immersion mask into the stencil, the surroundings where it
    /// is, then the render context's own (its fade at the mask's edge), which ends it. False, it wasn't drawn (the
    /// layer isn't layered, or has no render context): the drawable's views are as they were.
    @discardableResult
    func encode(_ drawable: LayerRenderer.Drawable, layer: LayerRenderer, commands: MTLCommandBuffer,
                head: simd_float4x4, immersion: Float, scenery: Scenery?) -> Bool {
        let configuration = layer.configuration
        let stencilFormat = configuration.drawableRenderContextStencilFormat
        guard configuration.layout == .layered, stencilFormat != .invalid,
              let color = drawable.colorTextures.first, let depth = drawable.depthTextures.first,
              // (a depth and stencil format: the drawable's depth is the stencil too; a stencil alone, one of ours)
              let stencil = depth.pixelFormat == stencilFormat ? depth : stencilTexture(like: color, format: stencilFormat)
        else { return false }
        let views = drawable.views
        let map = configuration.isFoveationEnabled ? drawable.rasterizationRateMaps.first : nil
        var mappings = views.indices.map {
            MTLVertexAmplificationViewMapping(viewportArrayIndexOffset: UInt32($0),
                                              renderTargetArrayIndexOffset: UInt32(views[$0].textureMap.sliceIndex))
        }
        let drawn = immersion > 0 && views.count <= amplification
        func viewProjection(_ i: Int) -> simd_float4x4 {
            let i = min(i, views.count - 1)
            return drawable.computeProjection(viewIndex: i) * (head * views[i].transform).inverse
        }
        // The course, into its picture (before the drawable's last pass)
        var laidCourse = false
        if drawn, let scenery, let picture = picture(like: color) {
            let place = placement(scenery, head: head)
            let pass = MTLRenderPassDescriptor()
            pass.colorAttachments[0].texture = picture.color
            pass.colorAttachments[0].loadAction = .clear
            pass.colorAttachments[0].clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 0)
            pass.colorAttachments[0].storeAction = .store
            pass.depthAttachment.texture = picture.depth
            pass.depthAttachment.loadAction = .clear
            pass.depthAttachment.clearDepth = 0  // (reversed: far)
            pass.depthAttachment.storeAction = .store
            pass.renderTargetArrayLength = views.count
            pass.rasterizationRateMap = map
            if let encoder = commands.makeRenderCommandEncoder(descriptor: pass) {
                encoder.setViewports(views.map(\.textureMap.viewport))
                encoder.setVertexAmplificationCount(views.count, viewMappings: &mappings)
                let eye = SIMD3(head.columns.3.x, head.columns.3.y, head.columns.3.z)
                let roomFromSky = simd_float4x4(translation: eye) * place.turn
                    * simd_float4x4(scale: 1 / Scenery.unitsPerMetre)
                course.encodeScenery(scenery.frame, into: encoder,
                                     eyes: GameRenderer.SceneryEyes(viewProjection: (viewProjection(0), viewProjection(1))),
                                     roomFromWorld: place.roomFromWorld, roomFromSky: roomFromSky)
                encoder.endEncoding()
                laidCourse = true
            }
        }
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
        pass.rasterizationRateMap = map
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return false }
        if !logged {
            logged = true
            ImmersiveRenderer.log.info("Surroundings: \(views.count) views, \(color.width)×\(color.height)×\(color.arrayLength), immersion \(immersion), course \(scenery.map { Int($0.index) } ?? -1)")
        }
        context.drawMaskOnStencilAttachment(commandEncoder: encoder, value: UInt8(Self.maskValue))
        guard drawn else {  // (nothing in: the mask alone)
            context.endEncoding(commandEncoder: encoder)
            return true
        }
        // (the mask's pass changed the encoder's depth, stencil, viewports and amplification: ours again)
        encoder.setViewports(views.map(\.textureMap.viewport))
        encoder.setVertexAmplificationCount(views.count, viewMappings: &mappings)
        encoder.setStencilReferenceValue(Self.maskValue)
        encoder.setCullMode(.none)
        if laidCourse, let picture {
            var slices = views.map { UInt32($0.textureMap.sliceIndex) } + [0, 0]
            encoder.setRenderPipelineState(laidPipeline)
            encoder.setDepthStencilState(laidState)
            encoder.setFragmentTexture(picture.color, index: 0)
            encoder.setFragmentBytes(&slices, length: 4 * slices.count, index: 0)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            encoder.setRenderPipelineState(laidDepthPipeline)
            encoder.setDepthStencilState(laidDepthState)
            encoder.setFragmentTexture(picture.depth, index: 0)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        } else {
            encoder.setRenderPipelineState(pipeline)
            encoder.setDepthStencilState(depthStencil)
            var eyes = Eyes(viewProjection: (viewProjection(0), viewProjection(1)), roomFromScene: matrix_identity_float4x4)
            encoder.setVertexBuffer(vertices, offset: 0, index: 0)
            encoder.setVertexBytes(&eyes, length: MemoryLayout<Eyes>.stride, index: 1)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: vertexCount)
        }
        context.endEncoding(commandEncoder: encoder)
        return true
    }

    /// The course in the room: its spot on the floor (y 0) under your head, turned so that the way you look is the
    /// way the level faces you there; kept while it's the same course
    private func placement(_ scenery: Scenery, head: simd_float4x4)
        -> (roomFromWorld: simd_float4x4, turn: simd_float4x4) {
        if let placed, placed.index == scenery.index { return (placed.roomFromWorld, placed.turn) }
        let forward = -SIMD2(head.columns.2.x, head.columns.2.z)
        let look = simd_length(forward) > 1e-3 ? atan2(forward.x, forward.y) : 0
        let turn = simd_float4x4(yRotation: look - scenery.yaw)
        let roomFromWorld = simd_float4x4(translation: SIMD3(head.columns.3.x, 0, head.columns.3.z)) * turn
            * simd_float4x4(scale: 1 / Scenery.unitsPerMetre) * simd_float4x4(translation: -scenery.spot)
        placed = (scenery.index, roomFromWorld, turn)
        return (roomFromWorld, turn)
    }

    /// The course's picture, the drawable's size and slices
    private func picture(like color: MTLTexture) -> (color: MTLTexture, depth: MTLTexture)? {
        if let p = picture, p.color.width == color.width, p.color.height == color.height,
           p.color.arrayLength == color.arrayLength { return p }
        let d = MTLTextureDescriptor()
        d.textureType = color.textureType
        d.pixelFormat = color.pixelFormat
        d.width = color.width
        d.height = color.height
        d.arrayLength = color.arrayLength
        d.usage = [.renderTarget, .shaderRead]
        d.storageMode = .private
        guard let c = device.makeTexture(descriptor: d) else { return nil }
        d.pixelFormat = .depth32Float
        guard let z = device.makeTexture(descriptor: d) else { return nil }
        picture = (c, z)
        return picture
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

extension simd_float4x4 {
    init(translation t: SIMD3<Float>) {
        self = matrix_identity_float4x4
        columns.3 = SIMD4(t, 1)
    }
    init(scale s: Float) {
        self = simd_float4x4(diagonal: SIMD4(s, s, s, 1))
    }
    /// Turned about y by `angle` (radians): a direction at the game's yaw a (sin a, cos a in x, z) to a + angle
    init(yRotation angle: Float) {
        let c = cos(angle), s = sin(angle)
        self = simd_float4x4(SIMD4(c, 0, -s, 0), SIMD4(0, 1, 0, 0), SIMD4(s, 0, c, 0), SIMD4(0, 0, 0, 1))
    }
}
