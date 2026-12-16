import CompositorServices
import Metal
import simd

/// What your room gives way to (Options › Graphics › Surroundings): one of the game's courses all round you, behind
/// everything the room draws, so the window, Mario and the rest show over it wherever they are. (Not the Digital
/// Crown's progressive immersion: visionOS shows nothing of the space outside the Crown's portal, the window too.)
/// - For each eye, the course is drawn as the game's draws are (GameRenderer.encodeScenery) into a picture of its
///   own, with its own depth, so its hills cover what's beyond them whatever is drawn in the room; then laid behind
///   what the eye's pass drew (what's drawn covers it by its alpha), and its depth where nothing was drawn (for the
///   compositor).
/// - Room nearby: the course everywhere, or from a few metres away, your room nearer (the course fading in from
///   there; its sky always there).
/// - You stand where the level starts Mario, on the ground there, at your feet where you were when it first showed,
///   facing the way he does; its sky round your head, beyond everything.
final class Surroundings {
    private let device: MTLDevice
    /// The course's drawing (its own pipelines, into a picture)
    private let course: GameRenderer
    private let laidPipeline: MTLRenderPipelineState
    private let laidDepthPipeline: MTLRenderPipelineState
    private let laidState: MTLDepthStencilState
    private let laidDepthState: MTLDepthStencilState
    /// Each view's picture: colour and depth, its colour's size
    private var pictures: [Int: (color: MTLTexture, depth: MTLTexture)] = [:]
    /// Where the course stands in the room (its spot at your feet, facing the way it does), for the course shown
    private var placed: (index: Int32, roomFromWorld: simd_float4x4, turn: simd_float4x4)?
    /// (once, the first frame it's drawn)
    private var logged = false

    init?(device: MTLDevice, library: MTLLibrary, frames: GameFrames, colorFormat: MTLPixelFormat,
          depthFormat: MTLPixelFormat) {
        let laid = MTLRenderPipelineDescriptor()
        laid.vertexFunction = library.makeFunction(name: "scenery_laid_vertex")
        laid.fragmentFunction = library.makeFunction(name: "scenery_laid_fragment")
        laid.colorAttachments[0].pixelFormat = colorFormat
        laid.depthAttachmentPixelFormat = depthFormat
        laid.rasterSampleCount = 1
        // Behind what's there: what's drawn covers it by its alpha (premultiplied), and it shows through the rest
        let c = laid.colorAttachments[0]!
        c.isBlendingEnabled = true
        c.sourceRGBBlendFactor = .oneMinusDestinationAlpha
        c.destinationRGBBlendFactor = .one
        c.sourceAlphaBlendFactor = .oneMinusDestinationAlpha
        c.destinationAlphaBlendFactor = .one
        let laidDepth = laid.copy() as! MTLRenderPipelineDescriptor
        laidDepth.fragmentFunction = library.makeFunction(name: "scenery_depth_fragment")
        laidDepth.colorAttachments[0].isBlendingEnabled = false
        laidDepth.colorAttachments[0].writeMask = []
        let over = MTLDepthStencilDescriptor()
        over.depthCompareFunction = .always
        let behind = MTLDepthStencilDescriptor()
        behind.depthCompareFunction = .greater  // (reversed depth: nearer is more; nothing drawn, 0)
        behind.isDepthWriteEnabled = true
        let target = GameRenderer.Target(colorFormat: colorFormat, depthFormat: .depth32Float, room: true,
                                         scenery: true)
        guard let laidPipeline = try? device.makeRenderPipelineState(descriptor: laid),
              let laidDepthPipeline = try? device.makeRenderPipelineState(descriptor: laidDepth),
              let laidState = device.makeDepthStencilState(descriptor: over),
              let laidDepthState = device.makeDepthStencilState(descriptor: behind),
              let course = GameRenderer(device: device, frames: frames, target: target)
        else { return nil }
        self.device = device
        (self.laidPipeline, self.laidDepthPipeline, self.laidState, self.laidDepthState, self.course) =
            (laidPipeline, laidDepthPipeline, laidState, laidDepthState, course)
    }

    /// After the eyes' passes, before the drawable is presented: the course behind what they drew. `begins`: how far
    /// from you it begins (metres; 0, everywhere).
    func encode(_ drawable: LayerRenderer.Drawable, layer: LayerRenderer, commands: MTLCommandBuffer,
                head: simd_float4x4, scenery: Scenery, begins: Float) {
        let place = placement(scenery, head: head)
        let maps = layer.configuration.isFoveationEnabled ? drawable.rasterizationRateMaps : []
        if !logged {
            logged = true
            ImmersiveRenderer.log.info("Surroundings: course \(scenery.index), \(scenery.frame.draws.count) draws, \(drawable.views.count) views")
        }
        for (index, view) in drawable.views.enumerated() {
            let map = view.textureMap
            guard map.textureIndex < drawable.colorTextures.count else { continue }
            let color = drawable.colorTextures[map.textureIndex], depth = drawable.depthTextures[map.textureIndex]
            let rateMap = maps.isEmpty ? nil : maps[min(map.textureIndex, maps.count - 1)]
            guard let picture = picture(index, like: color) else { continue }
            let roomFromEye = head * view.transform
            let at = SIMD3(roomFromEye.columns.3.x, roomFromEye.columns.3.y, roomFromEye.columns.3.z)
            let eye = GameRenderer.SceneryEye(
                viewProjection: drawable.computeProjection(viewIndex: index) * roomFromEye.inverse,
                eye: SIMD4(at, begins))
            // The course, into its picture
            let pass = MTLRenderPassDescriptor()
            pass.colorAttachments[0].texture = picture.color
            pass.colorAttachments[0].loadAction = .clear
            pass.colorAttachments[0].clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 0)
            pass.colorAttachments[0].storeAction = .store
            pass.depthAttachment.texture = picture.depth
            pass.depthAttachment.loadAction = .clear
            pass.depthAttachment.clearDepth = 0  // (reversed: far)
            pass.depthAttachment.storeAction = .store
            pass.rasterizationRateMap = rateMap
            guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { continue }
            encoder.setViewport(map.viewport)
            let roomFromSky = simd_float4x4(translation: at) * place.turn
                * simd_float4x4(scale: 1 / Scenery.unitsPerMetre)
            course.encodeScenery(scenery.frame, into: encoder, eye: eye, roomFromWorld: place.roomFromWorld,
                                 roomFromSky: roomFromSky)
            encoder.endEncoding()
            // Laid behind what the eye's pass drew
            let laid = MTLRenderPassDescriptor()
            laid.colorAttachments[0].texture = color
            laid.colorAttachments[0].slice = map.sliceIndex
            laid.colorAttachments[0].loadAction = .load
            laid.colorAttachments[0].storeAction = .store
            laid.depthAttachment.texture = depth
            laid.depthAttachment.slice = map.sliceIndex
            laid.depthAttachment.loadAction = .load
            laid.depthAttachment.storeAction = .store
            laid.rasterizationRateMap = rateMap
            guard let behind = commands.makeRenderCommandEncoder(descriptor: laid) else { continue }
            behind.setViewport(map.viewport)
            behind.setCullMode(.none)
            behind.setRenderPipelineState(laidPipeline)
            behind.setDepthStencilState(laidState)
            behind.setFragmentTexture(picture.color, index: 0)
            behind.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            behind.setRenderPipelineState(laidDepthPipeline)
            behind.setDepthStencilState(laidDepthState)
            behind.setFragmentTexture(picture.depth, index: 1)
            behind.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            behind.endEncoding()
        }
    }

    /// The course in the room: its spot on the floor under your head (as the room has it: ARKit's origin is on the
    /// floor; the simulator's at the head), turned so that the way you look is the way the level faces you there;
    /// kept while it's the same course
    private func placement(_ scenery: Scenery, head: simd_float4x4)
        -> (roomFromWorld: simd_float4x4, turn: simd_float4x4) {
        if let placed, placed.index == scenery.index { return (placed.roomFromWorld, placed.turn) }
        let forward = -SIMD2(head.columns.2.x, head.columns.2.z)
        let look = simd_length(forward) > 1e-3 ? atan2(forward.x, forward.y) : 0
        let turn = simd_float4x4(yRotation: look - scenery.yaw)
        let floor = min(0, head.columns.3.y - 1.5)
        let roomFromWorld = simd_float4x4(translation: SIMD3(head.columns.3.x, floor, head.columns.3.z)) * turn
            * simd_float4x4(scale: 1 / Scenery.unitsPerMetre) * simd_float4x4(translation: -scenery.spot)
        placed = (scenery.index, roomFromWorld, turn)
        return (roomFromWorld, turn)
    }

    /// A view's picture, its colour's size (one slice)
    private func picture(_ view: Int, like color: MTLTexture) -> (color: MTLTexture, depth: MTLTexture)? {
        if let p = pictures[view], p.color.width == color.width, p.color.height == color.height { return p }
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: color.pixelFormat, width: color.width,
                                                         height: color.height, mipmapped: false)
        d.usage = [.renderTarget, .shaderRead]
        d.storageMode = .private
        guard let c = device.makeTexture(descriptor: d) else { return nil }
        d.pixelFormat = .depth32Float
        guard let z = device.makeTexture(descriptor: d) else { return nil }
        pictures[view] = (c, z)
        return (c, z)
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
