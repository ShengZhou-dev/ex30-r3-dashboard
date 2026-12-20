import Foundation

struct MotionReading {
    let timestamp: TimeInterval
    let north: Double
    let west: Double
    let yawRate: Double
}

struct SpeedEstimator {
    private struct Anchor {
        let fixTime: TimeInterval
        let north: Double
        let west: Double
        var speed: Double
        var acceleration = 0.0
        var angleChange = 0.0
        var stopped = false
    }

    private static let maxAge: TimeInterval = 5
    private static let motionFreshness: TimeInterval = 0.35
    private static let sampleGap: TimeInterval = 0.20
    private var anchor: Anchor?
    private var lastMotion: MotionReading?
    private var stableSince: TimeInterval?

    mutating func reset() {
        self = SpeedEstimator()
    }

    mutating func observeGPS(_ packet: GPSPacket, fixTime: TimeInterval, now: TimeInterval) {
        guard let course = packet.courseTenths, let speed = packet.speedCMS,
              let lastMotion, let stableSince,
              (0...1.2).contains(now - fixTime),
              now - stableSince >= 0.35,
              (0...Self.motionFreshness).contains(now - lastMotion.timestamp) else {
            anchor = nil
            return
        }

        let radians = Double(course) * .pi / 1_800
        anchor = Anchor(fixTime: fixTime, north: cos(radians), west: -sin(radians),
                        speed: Double(speed) / 100)
    }

    mutating func observeMotion(_ motion: MotionReading?, now: TimeInterval) {
        guard let motion, (0...Self.motionFreshness).contains(now - motion.timestamp),
              motion.north.isFinite, motion.west.isFinite, motion.yawRate.isFinite else {
            reset()
            return
        }

        guard let previous = lastMotion else {
            lastMotion = motion
            stableSince = motion.timestamp
            return
        }

        let elapsed = motion.timestamp - previous.timestamp
        if elapsed <= 0 { return }
        lastMotion = motion
        guard elapsed <= Self.sampleGap else {
            stableSince = motion.timestamp
            anchor = nil
            return
        }
        guard var prediction = anchor else { return }
        guard motion.timestamp - prediction.fixTime < Self.maxAge else {
            anchor = nil
            return
        }

        prediction.angleChange += abs(motion.yawRate) * elapsed
        let lateral = -prediction.west * motion.north + prediction.north * motion.west
        guard prediction.angleChange < 0.45, abs(lateral) < 3.6 else {
            anchor = nil
            return
        }

        let forward = prediction.north * motion.north + prediction.west * motion.west
        let target = abs(forward) < 0.12 ? 0 : min(5, max(-8, forward))
        let previousAcceleration = prediction.acceleration
        let alpha = elapsed / (0.24 + elapsed)
        prediction.acceleration += alpha * (target - prediction.acceleration)
        let integrationTime = min(elapsed, max(0, motion.timestamp - prediction.fixTime))
        if !prediction.stopped {
            prediction.speed = min(100, max(0, prediction.speed +
                (previousAcceleration + prediction.acceleration) / 2 * integrationTime))
            prediction.stopped = prediction.speed <= 0.35
        }
        anchor = prediction
    }

    func reading(now: TimeInterval) -> GPSPacket? {
        guard let anchor, let lastMotion,
              (0..<Self.maxAge).contains(now - anchor.fixTime),
              (0...Self.motionFreshness).contains(now - lastMotion.timestamp) else {
            return nil
        }
        let speed = anchor.stopped ? 0 : anchor.speed
        return .estimated(speedCMS: UInt16((speed * 100).rounded()))
    }
}
