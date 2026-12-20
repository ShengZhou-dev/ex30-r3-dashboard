import Foundation

enum ThemeChoice: String, CaseIterable {
    case automatic, day, night
    var title: String {
        switch self {
        case .automatic: "日出日落"
        case .day: "白底"
        case .night: "黑底"
        }
    }
}

struct SunClock {
    let localSeconds: UInt32
    let mode: UInt8
    let sunrise: Int
    let sunset: Int

    // NOAA fractional year, equation of time and apparent sunrise zenith.
    // https://gml.noaa.gov/grad/solcalc/solareqns.PDF
    // Use unshifted WGS84. Map calibration is purely a display preference.
    init(date: Date, zone: TimeZone, choice: ThemeChoice, latitude: Double?, longitude: Double?) {
        let offset = zone.secondsFromGMT(for: date)
        localSeconds = UInt32(clamping: Int(date.timeIntervalSince1970) + offset)
        guard choice == .automatic, let latitude, let longitude,
              (-90...90).contains(latitude), (-180...180).contains(longitude) else {
            sunrise = 0
            sunset = 0
            mode = choice == .automatic ? 3 : (choice == .day ? 1 : 0)
            return
        }
        var calendar = Calendar(identifier: .gregorian)
        calendar.timeZone = zone
        let day = calendar.ordinality(of: .day, in: .year, for: date) ?? 1
        let year = calendar.range(of: .day, in: .year, for: date)?.count ?? 365
        let g = 2 * Double.pi * Double(day - 1) / Double(year)
        let eq = 229.18 * (0.000075 + 0.001868*cos(g) - 0.032077*sin(g)
            - 0.014615*cos(2*g) - 0.040849*sin(2*g))
        let dec = 0.006918 - 0.399912*cos(g) + 0.070257*sin(g)
            - 0.006758*cos(2*g) + 0.000907*sin(2*g) - 0.002697*cos(3*g) + 0.00148*sin(3*g)
        let rad = Double.pi / 180
        let phi = latitude * rad
        let angle = (cos(90.833 * rad) - sin(phi)*sin(dec)) / (cos(phi)*cos(dec))
        guard angle > -1, angle < 1 else {
            mode = angle <= -1 ? 1 : 0
            sunrise = 0
            sunset = 0
            return
        }
        let noon = 720 - longitude*4 - eq + Double(offset)/60
        let half = 4 * acos(angle) / rad
        func minute(_ t: Double) -> Int { (Int(t.rounded()) % 1440 + 1440) % 1440 }
        let rise = minute(noon - half), set = minute(noon + half)
        if rise == set {
            sunrise = 0
            sunset = 0
            mode = half > 360 ? 1 : 0
        } else {
            sunrise = rise
            sunset = set
            mode = 2
        }
    }

    var isDay: Bool? {
        if mode == 3 { return nil }
        if mode != 2 { return mode == 1 }
        let m = Int(localSeconds / 60 % 1440)
        return sunrise < sunset ? m >= sunrise && m < sunset : m >= sunrise || m < sunset
    }

    var detail: String {
        func hm(_ m: Int) -> String { String(format: "%02d:%02d", m/60, m%60) }
        if mode == 3 { return "等待定位，暂时保留仪表底色" }
        if mode == 2 { return "日出 " + hm(sunrise) + "  ·  日落 " + hm(sunset) + "  ·  当地估算" }
        return mode == 1 ? "全天白底" : "全天黑底"
    }

    var data: Data {
        var bytes = Data([0x43, 1, mode, 0])
        for shift in stride(from: 0, to: 32, by: 8) {
            bytes.append(UInt8(truncatingIfNeeded: localSeconds >> shift))
        }
        for m in [sunrise, sunset] {
            bytes.append(UInt8(truncatingIfNeeded: m))
            bytes.append(UInt8(m >> 8))
        }
        return bytes
    }
}

// Deadlines are checked again on resume because iOS can suspend timers.
enum PhoneLinkHealth {
    static func stalled(now: TimeInterval, connecting: TimeInterval?,
                        discovering: TimeInterval?, reading: TimeInterval?,
                        writing: TimeInterval?, paired: Bool) -> Bool {
        if let connecting, now - connecting >= 12 { return true }
        if let discovering, now - discovering >= 45 { return true }
        if let reading, now - reading >= 12 { return true }
        if let writing, now - writing >= (paired ? 12 : 45) { return true }
        return false
    }
}
