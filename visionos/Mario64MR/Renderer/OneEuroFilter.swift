// Adapted from zlinoliver's Mario 64 MR Vision (Core/Input/OneEuroFilter.swift,
// https://github.com/zlinoliver/mario64mr-vision), under its MIT License:
//
//     Copyright (c) 2026 zlinoliver
//
//     Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
//     documentation files (the "Software"), to deal in the Software without restriction, including without
//     limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the
//     Software, and to permit persons to whom the Software is furnished to do so, subject to the following
//     conditions:
//
//     The above copyright notice and this permission notice shall be included in all copies or substantial
//     portions of the Software.
//
//     THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED
//     TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
//     THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
//     CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
//     DEALINGS IN THE SOFTWARE.

import simd

/// The One Euro filter (Casiez, Roussel and Vogel, 2012) for a point: smoothed a lot while it moves slowly (the hand
/// tracking's jitter, which the window's and the diorama's two-handed moves make into a wobble of their size and
/// turn), and little while it moves fast (no lag behind a quick move).
struct OneEuroFilter3 {
    /// The least cutoff (Hz), at rest; and how much it rises with speed (per metre a second)
    var minCutoff: Float = 1.2
    var beta: Float = 0.8
    /// The cutoff for the speed itself (Hz)
    var speedCutoff: Float = 1.0
    private var last: SIMD3<Float>?
    private var speed = SIMD3<Float>.zero

    init(minCutoff: Float = 1.2, beta: Float = 0.8) {
        self.minCutoff = minCutoff
        self.beta = beta
    }

    /// Starting again from the next point (it's taken as it is)
    mutating func reset() {
        last = nil
        speed = .zero
    }

    /// `value` smoothed, `dt` seconds after the one before
    mutating func filter(_ value: SIMD3<Float>, dt: Float) -> SIMD3<Float> {
        guard let last, dt > 0 else {
            self.last = value
            speed = .zero
            return value
        }
        speed += ((value - last) / dt - speed) * Self.alpha(cutoff: speedCutoff, dt: dt)
        let cutoff = minCutoff + beta * simd_length(speed)
        let smoothed = last + (value - last) * Self.alpha(cutoff: cutoff, dt: dt)
        self.last = smoothed
        return smoothed
    }

    private static func alpha(cutoff: Float, dt: Float) -> Float {
        let tau = 1 / (2 * Float.pi * cutoff)
        return 1 / (1 + tau / dt)
    }
}
