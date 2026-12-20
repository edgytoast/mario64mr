import Metal
import simd

/// The surroundings' course (Options › Room › Surroundings): one of the game's levels, whole and at rest, drawn
/// once by the game as a frame of its own (sm64unity_scenery_capture, unity_scenery.inc.h), for the room's renderer
/// to stand you in (Surroundings). Its sky's draws are tagged 7, through no projection; the level's through an
/// orthographic one holding the whole world, so each comes back to the game's world through its projection undone.
struct Scenery {
    /// Which course (sm64unity_scenery_name)
    var index: Int32
    var frame: GameFrame
    /// Where you stand (game units: on the ground where Mario lands entering the level), and the way you face there
    /// (radians, the game's yaw: 0 towards +z, then towards +x)
    var spot: SIMD3<Float>
    var yaw: Float

    /// The course's sky's tag (unity_scenery.inc.h's UNITY_SCENERY_SKY_TAG)
    static let skyTag: Int32 = 7
    /// Game units a metre (Mario about 1.6 m tall)
    static let unitsPerMetre: Float = 100

    /// On the game thread, between ticks (the next tick draws the game's own frame again): the course drawn and
    /// taken, or nil if it wasn't
    static func capture(_ index: Int32, maker: GameFrameMaker) -> Scenery? {
        var spot = [Float](repeating: 0, count: 4)
        guard sm64unity_scenery_spot(index, &spot) == 1, sm64unity_scenery_capture(index) == 1 else { return nil }
        #if DEBUG
        // (-surroundingsspot x,y,z,yaw: stand there instead, to try a place without rebuilding the game)
        if let i = CommandLine.arguments.firstIndex(of: "-surroundingsspot"), i + 1 < CommandLine.arguments.count {
            let given = CommandLine.arguments[i + 1].split(separator: ",").compactMap { Float($0) }
            if given.count == 4 { spot = given }
        }
        #endif
        let frame = maker.make()
        let start = SIMD3(spot[0], spot[1], spot[2])
        // (the level's start is on the ground or just above it; entering, Mario drops in from 1000 units above it)
        let ground = frame.ground(under: SIMD2(start.x, start.z), below: start.y + 1000) ?? start.y
        return Scenery(index: index, frame: frame, spot: SIMD3(start.x, ground, start.z),
                       yaw: spot[3] * .pi / 180)
    }
}

extension GameFrame {
    /// A draw's clip space back to its own (the game's world, for the course's): its projection undone, and the x
    /// narrowing the PC port gives the game's 4:3 in a wider window (RoomPlacement.xScale)
    func unprojection(_ draw: Draw) -> simd_float4x4 {
        (simd_float4x4(diagonal: SIMD4(RoomPlacement.xScale(size), 1, 1, 1)) * draw.projection).inverse
    }

    /// The highest of the level's floors (draws tagged 0, facing up or down: either way round) under the point (x, z,
    /// game units) and below `top`
    func ground(under p: SIMD2<Float>, below top: Float) -> Float? {
        guard let vertices else { return nil }
        let floats = vertices.contents().bindMemory(to: Float.self, capacity: vertices.length / 4)
        var best: Float?
        for draw in draws where draw.tag == 0 && draw.floatsPerVertex >= 4 {
            let worldFromClip = unprojection(draw)
            func at(_ i: Int) -> SIMD3<Float> {
                let v = floats + draw.firstFloat + i * draw.floatsPerVertex
                let w = worldFromClip * SIMD4(v[0], v[1], v[2], v[3])
                return SIMD3(w.x, w.y, w.z) / w.w
            }
            var i = 0
            while i + 2 < draw.vertexCount {
                let a = at(i), b = at(i + 1), c = at(i + 2)
                i += 3
                // (the point inside the triangle seen from above, and the triangle's height there)
                let d = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z)
                guard abs(d) > 1e-6, abs(simd_normalize(simd_cross(b - a, c - a)).y) > 0.5 else { continue }
                let u = ((b.z - c.z) * (p.x - c.x) + (c.x - b.x) * (p.y - c.z)) / d
                let v = ((c.z - a.z) * (p.x - c.x) + (a.x - c.x) * (p.y - c.z)) / d
                guard u >= 0, v >= 0, u + v <= 1 else { continue }
                let y = u * a.y + v * b.y + (1 - u - v) * c.y
                if y <= top, y > (best ?? -.infinity) { best = y }
            }
        }
        return best
    }
}
