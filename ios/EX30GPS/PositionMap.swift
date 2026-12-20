import CoreLocation
import MapKit
import UIKit

/// Local, opt-in map display adjustment. Does not change CLLocation samples,
/// vehicle telemetry, or the relative GPS-only track. This bounding box is
/// just a coarse guard, not a country classifier.
enum MapProjection {
    static func display(_ point: CLLocationCoordinate2D, mainland: Bool) -> CLLocationCoordinate2D {
        let lat = point.latitude
        let lon = point.longitude
        guard mainland, (72.004...137.8347).contains(lon), (0.8293...55.8271).contains(lat) else {
            return point
        }
        let x = lon - 105
        let y = lat - 35
        func wave(_ v: Double, _ period: Double) -> Double { sin(.pi * v / period) }
        let ripple = 20 * (wave(x, 1.0/6) + wave(x, 0.5))
        let north = 20 * wave(y, 1) + 40 * wave(y, 3) + 160 * wave(y, 12) + 320 * wave(y, 30)
        let east = 20 * wave(x, 1) + 40 * wave(x, 3) + 150 * wave(x, 12) + 300 * wave(x, 30)
        let root = sqrt(abs(x))
        let dy = -100 + 2*x + 3*y + 0.2*y*y + 0.1*x*y + 0.2*root + (ripple+north)*2/3
        let dx = 300 + x + 2*y + 0.1*x*x + 0.1*x*y + 0.1*root + (ripple+east)*2/3
        let phi = lat * .pi / 180
        let eccentricitySquared = 0.006693421622965943
        let m = 1 - eccentricitySquared * sin(phi) * sin(phi)
        let n = 6378245 / sqrt(m)
        let perDegree = n * .pi / 180
        return CLLocationCoordinate2D(latitude: lat + dy * m / (perDegree * (1 - eccentricitySquared)),
                                      longitude: lon + dx / (perDegree * cos(phi)))
    }
}

struct MapMarker {
    let id: UInt8
    let x: UInt16
    let y: UInt16
    let radius: UInt8
    var coordinates: [UInt8] {
        [UInt8(truncatingIfNeeded: x), UInt8(x >> 8), UInt8(truncatingIfNeeded: y), UInt8(y >> 8), radius]
    }
    func update(at date: Date) -> Data {
        let age = min(149, max(0, Int(-date.timeIntervalSinceNow * 10)))
        return Data([5, id, UInt8(age)] + coordinates)
    }
}


/// Basemaps and fixes are scoped to the active map session and held in memory.
final class PositionMap {
    var highResolution = false
    var mainlandCorrection = false
    private var size: CGSize {
        highResolution ? CGSize(width: 440, height: 208) : CGSize(width: 640, height: 304)
    }
    private var imageScale: CGFloat { highResolution ? 2 : 1 }
    private var nextID: UInt8 = 0
    private var offered: MKMapSnapshotter.Snapshot?
    private var active: MKMapSnapshotter.Snapshot?
    private var activeID: UInt8 = 0
    var onMarker: ((Data) -> Void)?
    var canStart: (() -> Bool)?
    func confirmed(_ id: UInt8) {
        guard id != 0, id == nextID else { return }
        active = offered
        activeID = id
    }
    func invalidateMarker() {
        active = nil
        activeID = 0
        lastImage = .distantPast
    }
    private func coordinate(_ fix: CLLocation) -> CLLocationCoordinate2D {
        MapProjection.display(fix.coordinate, mainland: mainlandCorrection)
    }
    private var street: MKMapSnapshotter.Snapshot?
    private var area: MKMapSnapshotter.Snapshot?
    private var request: MKMapSnapshotter?
    private var lastRequest = Date.distantPast
    private var lastImage = Date.distantPast
    private var fixes: [CLLocation] = []
    private var foreground: Bool { UIApplication.shared.applicationState == .active }
    var byteBudget = 16_000
    var onImage: ((Data, Date, DisplayTheme, MapMarker?) -> Void)?
    var onStatus: ((String) -> Void)?

    func enterBackground() {
        let pending = request
        request = nil
        pending?.cancel()
        lastRequest = .distantPast
    }

    func reset() {
        enterBackground()
        offered = nil
        invalidateMarker()
        street = nil
        area = nil
        fixes.removeAll()
        lastImage = .distantPast
    }

    func update(_ fix: CLLocation, theme: DisplayTheme, canSend: Bool) {
        guard (-0.5...5).contains(-fix.timestamp.timeIntervalSinceNow),
              CLLocationCoordinate2DIsValid(fix.coordinate), fix.horizontalAccuracy >= 0 else {
            onStatus?("等待新的定位")
            return
        }
        guard fix.horizontalAccuracy <= 100 else {
            onStatus?("定位精度约 ±\(Int(fix.horizontalAccuracy.rounded())) 米，等待改善")
            return
        }
        if let last = fixes.last, fix.timestamp <= last.timestamp { return }
        fixes.append(fix)
        if fixes.count > 120 { fixes.removeFirst() }

        if foreground, request == nil, Date.now.timeIntervalSince(lastRequest) >= 5 {
            if !covers(street, fix, margin: 0.23) {
                loadMap(at: fix, theme: theme, overview: false)
            } else if !covers(area, fix, margin: 0.18) {
                loadMap(at: fix, theme: theme, overview: true)
            }
        }
        guard canSend else { return }
        if highResolution, let active, covers(active, fix), active === street || !covers(street, fix) {
            let marker = self.marker(on: active, fix: fix, id: activeID)
            onMarker?(marker.update(at: fix.timestamp))
            return
        }
        guard Date.now.timeIntervalSince(lastImage) >= (highResolution ? 1 : 5) else { return }
        // The pending MapKit request can only finish in foreground. Existing
        // images and GPS coordinates can still be drawn immediately in background.
        if foreground && request != nil && !covers(street, fix) && !covers(area, fix) { return }
        send(fix, theme: theme)
    }

    private func covers(_ snapshot: MKMapSnapshotter.Snapshot?, _ fix: CLLocation,
                        margin: CGFloat = 0.075) -> Bool {
        guard let snapshot else { return false }
        let safe = CGRect(origin: .zero, size: size).insetBy(dx: size.width * margin,
                                                             dy: max(28, size.height * margin))
        return safe.contains(snapshot.point(for: coordinate(fix)))
    }

    private func loadMap(at fix: CLLocation, theme: DisplayTheme, overview: Bool) {
        let options = MKMapSnapshotter.Options()
        options.size = size
        options.scale = imageScale
        options.traitCollection = UITraitCollection(userInterfaceStyle: theme == .day ? .light : .dark)
        let height: Double = overview ? 7500 : (highResolution ? 520 : 750)
        options.region = MKCoordinateRegion(center: coordinate(fix), latitudinalMeters: height,
                                            longitudinalMeters: height * size.width / size.height)
        let style = MKStandardMapConfiguration(elevationStyle: .flat, emphasisStyle: highResolution ? .default : .muted)
        if highResolution { style.pointOfInterestFilter = .excludingAll }
        options.preferredConfiguration = style
        let pending = MKMapSnapshotter(options: options)
        request = pending
        lastRequest = .now
        if street == nil { onStatus?("正在获取苹果底图") }
        pending.start(with: .main) { [weak self, weak pending] snapshot, _ in
            guard let self, let pending, self.request === pending else { return }
            request = nil
            if let snapshot {
                if overview { area = snapshot } else { street = snapshot }
            }
            guard let current = fixes.last, -current.timestamp.timeIntervalSinceNow < 8 else { return }
            if canStart?() != false && ((!overview && highResolution && snapshot != nil) || Date.now.timeIntervalSince(lastImage) >= 5) {
                send(current, theme: theme)
            }
            if !overview, snapshot != nil, foreground, !covers(area, current, margin: 0.18) {
                loadMap(at: current, theme: theme, overview: true)
            }
        }
    }

    private func marker(on map: MKMapSnapshotter.Snapshot, fix: CLLocation, id: UInt8) -> MapMarker {
        let location = coordinate(fix)
        let p = map.point(for: location)
        let north = CLLocationCoordinate2D(latitude: location.latitude + 0.001, longitude: location.longitude)
        let q = CLLocationCoordinate2DIsValid(north) ? map.point(for: north) : p
        let radius = hypot(q.x - p.x, q.y - p.y) * imageScale * fix.horizontalAccuracy / 111.2
        return MapMarker(id: id, x: UInt16((p.x * imageScale).rounded()), y: UInt16((p.y * imageScale).rounded()),
                         radius: UInt8(min(96, max(12, radius.rounded()))))
    }

    private func send(_ fix: CLLocation, theme: DisplayTheme) {
        let map = covers(street, fix) ? street : (covers(area, fix) ? area : nil)
        if highResolution, let map, active === map {
            onMarker?(marker(on: map, fix: fix, id: activeID).update(at: fix.timestamp))
            return
        }
        var pin: MapMarker?
        let format = UIGraphicsImageRendererFormat()
        format.scale = imageScale
        format.opaque = true
        format.preferredRange = .standard
        let image = UIGraphicsImageRenderer(size: size, format: format).image { context in
            let point: CGPoint
            let radius: CGFloat
            if let map {
                map.image.draw(in: CGRect(origin: .zero, size: size))
                if highResolution {
                    nextID = nextID == 255 ? 1 : nextID + 1
                    pin = marker(on: map, fix: fix, id: nextID)
                    offered = map
                    return
                }
                let display = coordinate(fix)
                point = map.point(for: display)
                let north = CLLocationCoordinate2D(latitude: display.latitude + 0.001,
                                                   longitude: display.longitude)
                if CLLocationCoordinate2DIsValid(north) {
                    let ref = map.point(for: north)
                    radius = min(60, max(8, hypot(ref.x - point.x, ref.y - point.y) * fix.horizontalAccuracy / 111.2))
                } else {
                    radius = 8
                }
            } else {
                drawTrack(around: fix, day: theme == .day, context: context.cgContext)
                point = CGPoint(x: size.width / 2, y: size.height / 2)
                radius = min(60, max(8, fix.horizontalAccuracy / 2.5))
            }
            UIColor.systemBlue.withAlphaComponent(0.16).setFill()
            UIBezierPath(arcCenter: point, radius: radius, startAngle: 0,
                         endAngle: 2 * .pi, clockwise: true).fill()
            let dot = UIBezierPath(arcCenter: point, radius: 8, startAngle: 0, endAngle: 2 * .pi, clockwise: true)
            UIColor.systemBlue.setFill()
            dot.fill()
            UIColor.white.setStroke()
            dot.lineWidth = 2.5
            dot.stroke()
        }
        lastImage = .now
        var jpeg: Data?
        let qualities: [CGFloat] = highResolution ? [0.94, 0.89, 0.84, 0.78, 0.72, 0.65, 0.56, 0.48, 0.4] :
            [0.64, 0.42, 0.25, 0.14, 0.08, 0.04]
        for quality in qualities {
            if let data = image.jpegData(compressionQuality: quality), (1...65535).contains(data.count) {
                jpeg = data
                if data.count <= byteBudget { break }
            }
        }
        if let jpeg {
            print("EX30 map source: \(foreground ? "foreground" : "background"), \(map == nil ? "GPS track" : "Apple map")")
            onImage?(jpeg, fix.timestamp, theme, pin)
        } else {
            onStatus?("这张底图过大，等待下一张")
        }
    }

    /// North-up local view. Only actual fixes from this session form the trace.
    private func drawTrack(around fix: CLLocation, day: Bool, context: CGContext) {
        let origin = MKMapPoint(fix.coordinate)
        let scale = MKMetersPerMapPointAtLatitude(fix.coordinate.latitude) / 2.5
        let center = CGPoint(x: size.width / 2, y: size.height / 2)
        let background = day ? UIColor(white: 0.94, alpha: 1) : UIColor(red: 0.075, green: 0.11, blue: 0.15, alpha: 1)
        context.setFillColor(background.cgColor)
        context.fill(CGRect(origin: .zero, size: size))
        let ink = day ? UIColor.darkGray : UIColor.lightGray
        context.setStrokeColor(ink.withAlphaComponent(0.20).cgColor)
        context.setLineWidth(1)
        for x in stride(from: center.x, through: size.width, by: 80) {
            for column in [x, size.width - x] {
                context.move(to: CGPoint(x: column, y: 0)); context.addLine(to: CGPoint(x: column, y: size.height))
            }
        }
        for y in stride(from: center.y, through: size.height, by: 80) {
            for row in [y, size.height - y] {
                context.move(to: CGPoint(x: 0, y: row)); context.addLine(to: CGPoint(x: size.width, y: row))
            }
        }
        context.strokePath()
        context.setStrokeColor(UIColor.systemBlue.cgColor)
        context.setLineWidth(3)
        context.setLineJoin(.round)
        var previous: CLLocation?
        for sample in fixes {
            let p = MKMapPoint(sample.coordinate)
            let dx = p.x - origin.x
            let world = MKMapSize.world.width
            let wrapped = dx - (dx / world).rounded() * world
            let point = CGPoint(x: center.x + wrapped * scale, y: center.y + (p.y - origin.y) * scale)
            if let previous, sample.timestamp.timeIntervalSince(previous.timestamp) <= 15 {
                context.addLine(to: point)
            } else {
                context.move(to: point)
            }
            previous = sample
        }
        context.strokePath()
        let attributes: [NSAttributedString.Key: Any] = [.font: UIFont.systemFont(ofSize: 15, weight: .semibold),
                                                         .foregroundColor: ink]
        ("GPS TRACK" as NSString).draw(at: CGPoint(x: 15, y: 12), withAttributes: attributes)
        ("200 m" as NSString).draw(at: CGPoint(x: 15, y: size.height - 32), withAttributes: attributes)
        context.setStrokeColor(ink.cgColor)
        context.setLineWidth(2)
        context.move(to: CGPoint(x: 15, y: size.height - 12))
        context.addLine(to: CGPoint(x: 95, y: size.height - 12))
        context.strokePath()
    }
}

/// Separate, ordered ATT writes. A new header supersedes any partial frame.
struct MapTransfer {
    let jpeg: Data
    let marker: MapMarker?
    let fix: Date
    let theme: DisplayTheme
    private var headerSent = false
    private(set) var offset = 0
    let started = ProcessInfo.processInfo.systemUptime

    var finished: Bool { offset == jpeg.count }

    init(_ jpeg: Data, fix: Date, theme: DisplayTheme, marker: MapMarker? = nil) {
        self.marker = marker
        self.jpeg = jpeg
        self.fix = fix
        self.theme = theme
    }

    mutating func next(maximum: Int, now: Date) -> Data? {
        let age = now.timeIntervalSince(fix)
        guard (-0.5..<15).contains(age), maximum >= 5 else { return nil }
        if !headerSent {
            if let marker {
                guard maximum >= 11 else { return nil }
                headerSent = true
                var header = Data([6, UInt8(truncatingIfNeeded: jpeg.count), UInt8(jpeg.count >> 8),
                                   UInt8(max(age, 0) * 10), theme == .day ? 1 : 0, marker.id])
                header.append(contentsOf: marker.coordinates)
                return header
            }
            headerSent = true
            return Data([1, UInt8(truncatingIfNeeded: jpeg.count), UInt8(jpeg.count >> 8),
                         UInt8(max(age, 0) * 10), theme == .day ? 1 : 0])
        }
        guard offset < jpeg.count else { return nil }
        let end = min(offset + min(512, maximum) - 3, jpeg.count)
        var bytes = Data([2, UInt8(truncatingIfNeeded: offset), UInt8(offset >> 8)])
        bytes.append(jpeg[offset..<end])
        offset = end
        return bytes
    }
}
