import Foundation

struct GPSPacket: Equatable {
    static let noFix = GPSPacket(speedCMS: nil, courseTenths: nil)

    let speedCMS: UInt16?
    let courseTenths: UInt16?
    let isEstimated: Bool

    init(speedCMS: UInt16?, courseTenths: UInt16?) {
        self.init(speedCMS: speedCMS, courseTenths: courseTenths, isEstimated: false)
    }

    private init(speedCMS: UInt16?, courseTenths: UInt16?, isEstimated: Bool) {
        self.speedCMS = speedCMS
        self.courseTenths = courseTenths
        self.isEstimated = isEstimated
    }

    static func estimated(speedCMS: UInt16) -> Self {
        GPSPacket(speedCMS: speedCMS, courseTenths: nil, isEstimated: true)
    }

    var speedKMH: Int? { speedCMS.map { (Int($0) * 36 + 500) / 1000 } }
    var courseDegrees: Int? { courseTenths.map { (Int($0) + 5) / 10 % 360 } }

    var data: Data {
        let speed = speedCMS ?? 0
        let course = courseTenths ?? 0
        let flags: UInt8 = (speedCMS == nil ? 0 : 1) | (courseTenths == nil ? 0 : 2)
        return Data([isEstimated ? 2 : 1, isEstimated ? flags | 4 : flags,
                     UInt8(truncatingIfNeeded: speed), UInt8(speed >> 8),
                     UInt8(truncatingIfNeeded: course), UInt8(course >> 8)])
    }
}

struct GPSMeasurement {
    let timestamp: Date
    let horizontalAccuracy: Double
    let speed: Double
    let speedAccuracy: Double
    let course: Double
    let courseAccuracy: Double

    func packet(at now: Date) -> GPSPacket {
        let age = now.timeIntervalSince(timestamp)
        guard (-0.5...2.0).contains(age),
              (0...35).contains(horizontalAccuracy),
              (0...100).contains(speed),
              (0...2.5).contains(speedAccuracy) else {
            return .noFix
        }

        let speedCMS = speed < 0.5 ? 0 : UInt16((speed * 100).rounded())
        guard speed >= 2, (0..<360).contains(course), (0...35).contains(courseAccuracy) else {
            return GPSPacket(speedCMS: speedCMS, courseTenths: nil)
        }
        let courseTenths = UInt16((course * 10).rounded()) % 3600
        return GPSPacket(speedCMS: speedCMS, courseTenths: courseTenths)
    }
}
