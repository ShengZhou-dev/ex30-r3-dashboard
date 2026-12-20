import Combine
import CoreBluetooth
import CoreLocation
import CoreMotion
import Foundation
import UIKit

enum DisplayTheme: String, CaseIterable {
    case night, day

    var command: Data { Data([0x54, 1, self == .day ? 1 : 0, 0, 0, 0]) }
    var title: String { self == .day ? "白底" : "深色" }
}

final class Bridge: NSObject, ObservableObject, CBCentralManagerDelegate, CBPeripheralDelegate,
                    CLLocationManagerDelegate {
    private enum Outbound {
        case telemetry(GPSPacket)
        case theme(DisplayTheme)
        case map(Data)
        case control(Data)
        case clock(Data)
        case trafficCapability
        case refreshServices

        var data: Data {
            switch self {
            case let .telemetry(packet): packet.data
            case let .theme(theme): theme.command
            case let .map(bytes), let .control(bytes), let .clock(bytes): bytes
            case .trafficCapability: Data([0x52, 2, 0, 0, 0, 0])
            case .refreshServices: Data([0x52, 1, 0, 0, 0, 0])
            }
        }
    }

    private static let themeKey = "dashboardTheme"
    private static let waitingForBoard = "已暂停，等待仪表连接"
    private let serviceID = CBUUID(string: "654B8001-A08C-4446-9A8A-C6AC441D4297")
    private let receiverID = CBUUID(string: "654B8002-A08C-4446-9A8A-C6AC441D4297")
    private let mapID = CBUUID(string: "654B8003-A08C-4446-9A8A-C6AC441D4297")
    private let controlID = CBUUID(string: "654B8004-A08C-4446-9A8A-C6AC441D4297")
    private var controlReceiver: CBCharacteristic?
    private var requestedRefresh: UUID?
    private var statusTimer: Timer?
    private var readingAt: TimeInterval?
    private var connectingAt: TimeInterval?
    private var discoveringAt: TimeInterval?
    private var writingAt: TimeInterval?
    private var scanAt: TimeInterval = 0
    private var scanNext = false
    private var monitor: Timer?
    private var lastHeartbeat: TimeInterval = 0
    private var clockPending: Data?
    private var legacyClock = false
    private var askTraffic = false
    private var trafficChecked = false
    @Published private(set) var lastTraffic = UserDefaults.standard.string(forKey: "lastTraffic")
    private var observedProbe = false
    private var solarPoint: CLLocationCoordinate2D?
    private var lastClockMinute: Int?
    @Published private(set) var solarDetail = "连接后根据当前位置估算"
    @Published private(set) var themeChoice = ThemeChoice(
        rawValue: UserDefaults.standard.string(forKey: "themeChoice") ?? "") ?? .automatic
    private var queuedControl: Data?
    private var controlSequence: UInt16 = 0
    private var controlDeadline: TimeInterval = 0
    private var lastStatusAt: TimeInterval = 0
    @Published private(set) var remote: R3Status?
    @Published private(set) var remoteBusy = false
    @Published private(set) var remoteMessage: String?
    private var mapReceiver: CBCharacteristic?
    private let positionMap = PositionMap()
    private var transfer: MapTransfer?
    private var mapBytesPerSecond: Double?
    private var clearMapPending = false
    private var probeMap = false
    private var pendingMarker: Data?
    @Published private(set) var mainlandCorrection = UserDefaults.standard.object(forKey: "mapChinaCorrection") as? Bool ?? true
    @Published private(set) var wideBoard = false
    @Published private(set) var mapEnabled = UserDefaults.standard.object(forKey: "widePositionMap") as? Bool ?? true
    @Published private(set) var mapStatus = "等待定位" {
        didSet {
            if oldValue != mapStatus { print("EX30 map: \(mapStatus)") }
        }
    }

    private let location = CLLocationManager()
    private var backgroundLocation: CLBackgroundActivitySession?
    private let motion = CMMotionManager()
    private var central: CBCentralManager?
    private var board: CBPeripheral?
    private var knownBoardID: UUID?
    private var receiver: CBCharacteristic?
    private var latest: GPSMeasurement?
    private var estimator = SpeedEstimator()
    private var polling: Timer?
    private var lastOfferedPacket: GPSPacket?
    private var lastOfferedAt: TimeInterval = 0
    private var reconnect: DispatchWorkItem?
    private var pairingRetry: DispatchWorkItem?
    private var pairingRetryCount = 0
    private var writePending = false
    private var inFlight: Outbound?
    private var themePending = false
    private var measuredOnLink = false
    private var didWriteToBoard = false

    @Published private(set) var running = false
    @Published private(set) var locationActive = false
    @Published private(set) var linkStatus = "未连接"
    @Published private(set) var locationStatus = "未启动"
    @Published private(set) var theme = DisplayTheme(
        rawValue: UserDefaults.standard.string(forKey: Bridge.themeKey) ?? "") ?? .night
    @Published private(set) var themeFeedback: String?

    private var hasConfirmedConnection: Bool {
        running && didWriteToBoard && board?.state == .connected
    }

    override init() {
        super.init()
        positionMap.onStatus = { [weak self] status in self?.mapStatus = status }
        positionMap.mainlandCorrection = mainlandCorrection
        positionMap.canStart = { [weak self] in self?.transfer == nil }
        positionMap.onMarker = { [weak self] data in
            guard let self, mapEnabled, hasConfirmedConnection, locationActive,
                  mapReceiver != nil, transfer == nil else { return }
            pendingMarker = data
            flush()
        }
        positionMap.onImage = { [weak self] jpeg, fix, theme, pin in
            guard let self, hasConfirmedConnection, mapReceiver != nil, locationActive,
                  mapEnabled, self.theme == theme, self.transfer == nil else { return }
            pendingMarker = nil
            self.transfer = MapTransfer(jpeg, fix: fix, theme: theme, marker: pin)
            mapStatus = positionMap.highResolution ? "正在发送高清地图 · \(jpeg.count / 1024) KB" : "正在向仪表发送地图"
            flush()
        }
        location.activityType = .automotiveNavigation
        location.desiredAccuracy = kCLLocationAccuracyBestForNavigation
        location.distanceFilter = kCLDistanceFilterNone
        location.pausesLocationUpdatesAutomatically = false
        location.showsBackgroundLocationIndicator = true
        location.delegate = self
    }

    func start() {
        guard !running else { return }
        running = true
        let timer = Timer(timeInterval: 2, repeats: true) { [weak self] _ in self?.monitorPhoneLink() }
        monitor = timer
        RunLoop.main.add(timer, forMode: .common)
        locationStatus = Self.waitingForBoard
        if let central {
            centralManagerDidUpdateState(central)
        } else {
            linkStatus = "正在启动蓝牙"
            central = CBCentralManager(delegate: self, queue: nil)
        }
    }

    func stop() {
        running = false
        monitor?.invalidate()
        monitor = nil
        scanNext = false
        knownBoardID = nil
        requestedRefresh = nil
        central?.stopScan()
        if let board { central?.cancelPeripheralConnection(board) }
        clearConnection()
        linkStatus = "未连接"
    }

    func appDidBecomeActive() {
        monitorPhoneLink()
        if hasConfirmedConnection { synchronizeClock(force: true) }
        updateLocationAuthorization()
        refreshRemote()
    }

    func appDidEnterBackground() {
        positionMap.enterBackground()
    }

    func reading(at now: Date) -> GPSPacket {
        guard locationActive, hasConfirmedConnection else { return .noFix }
        if let packet = latest?.packet(at: now), packet.speedCMS != nil {
            return packet
        }
        return estimator.reading(now: ProcessInfo.processInfo.systemUptime) ?? .noFix
    }

    func control(_ action: R3Action) {
        guard let remote, hasConfirmedConnection, controlReceiver != nil, !remoteBusy else { return }
        let now = ProcessInfo.processInfo.systemUptime
        guard now - lastStatusAt < 4 else {
            remoteMessage = "正在更新仪表状态，请稍后再试"
            refreshRemote()
            return
        }
        let next: UInt16 = remote.sequence == .max ? 1 : remote.sequence + 1
        guard let bytes = action.packet(for: remote, sequence: next) else { return }
        queuedControl = bytes
        controlSequence = next
        controlDeadline = now + 5
        remoteBusy = true
        remoteMessage = nil
        flush()
    }

    private func finishControl(_ message: String?) {
        queuedControl = nil
        remoteBusy = false
        remoteMessage = message
    }

    private func startRemote() {
        guard controlReceiver != nil, statusTimer == nil else { return }
        // Independent of location permission. Never poll a disconnected or background phone.
        let timer = Timer(timeInterval: 1, repeats: true) { [weak self] _ in self?.refreshRemote() }
        statusTimer = timer
        RunLoop.main.add(timer, forMode: .common)
        refreshRemote()
    }

    private func refreshRemote() {
        guard hasConfirmedConnection, let board, let controlReceiver,
              UIApplication.shared.applicationState == .active else { return }
        let now = ProcessInfo.processInfo.systemUptime
        if remoteBusy && now >= controlDeadline { finishControl("未收到仪表确认，请核对屏幕后再试") }
        if remote != nil && now - lastStatusAt >= 4 {
            remote = nil
            remoteMessage = "正在重新读取仪表状态"
        }
        guard readingAt == nil, queuedControl == nil else { return }
        readingAt = now
        board.readValue(for: controlReceiver)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic,
                    error: Error?) {
        guard running, peripheral == board, characteristic === controlReceiver else { return }
        readingAt = nil
        guard error == nil, let data = characteristic.value, let status = R3Status(data) else {
            remote = nil
            finishControl("无法读取 R3 状态，正在重试")
            return
        }
        lastStatusAt = ProcessInfo.processInfo.systemUptime
        if let test = status.traffic {
            if test.active { observedProbe = true }
            if test.finished {
                if observedProbe || lastTraffic != test.summary {
                    lastTraffic = test.summary
                    UserDefaults.standard.set(test.summary, forKey: "lastTraffic")
                }
                observedProbe = false
            }
        }
        if remote == nil { remoteMessage = nil }
        if remote != status { remote = status }
        if remoteBusy && status.sequence == controlSequence {
            switch status.result {
            case 0: finishControl(nil)
            case 1: finishControl("请确认 MC+ 已连接，OBD 车速为零")
            default: finishControl("仪表暂时无法执行，请稍后再试")
            }
        }
    }

    private var uptime: TimeInterval { ProcessInfo.processInfo.systemUptime }

    private func monitorPhoneLink() {
        guard running, let central, central.state == .poweredOn else { return }
        let now = uptime
        guard let board else {
            if reconnect == nil && (!central.isScanning || now - scanAt > 30) {
                if central.isScanning { central.stopScan() }
                connectOrScan(using: central)
            }
            return
        }
        if board.state == .disconnected || PhoneLinkHealth.stalled(now: now,
            connecting: connectingAt, discovering: discoveringAt, reading: readingAt,
            writing: writingAt, paired: didWriteToBoard) {
            rescan()
            return
        }
        if hasConfirmedConnection {
            synchronizeClock()
            if now - lastHeartbeat > 25 && !locationActive { offerLatest() }
        }
    }

    // Cancel only this phone's GATT session. A second attempt requires a
    // fresh advertisement, not another indefinite connect on a cached object.
    func rescan() {
        guard running, let central, central.state == .poweredOn else { return }
        central.stopScan()
        let stale = board
        clearConnection()
        if let stale { central.cancelPeripheralConnection(stale) }
        scanNext = true
        scheduleReconnect(using: central)
    }

    func setTheme(_ choice: ThemeChoice) {
        themeChoice = choice
        UserDefaults.standard.set(choice.rawValue, forKey: "themeChoice")
        themeFeedback = hasConfirmedConnection ? "正在切换底色" : "连接仪表后同步"
        synchronizeClock(force: true)
    }

    private func synchronizeClock(force: Bool = false) {
        let date = Date.now
        let minute = Int(date.timeIntervalSince1970 / 60)
        guard force || minute != lastClockMinute else { return }
        lastClockMinute = minute
        let clock = SunClock(date: date, zone: .autoupdatingCurrent, choice: themeChoice,
                             latitude: solarPoint?.latitude, longitude: solarPoint?.longitude)
        solarDetail = clock.detail
        let previous = theme
        if let light = clock.isDay {
            let effective: DisplayTheme = light ? .day : .night
            if effective != previous {
                resetMap()
                theme = effective
                UserDefaults.standard.set(effective.rawValue, forKey: Self.themeKey)
            }
        }
        guard hasConfirmedConnection else { return }
        if controlReceiver != nil && !legacyClock {
            clockPending = clock.data
        } else if force || previous != theme {
            themePending = true
        }
        flush()
    }

    func setMapEnabled(_ enabled: Bool) {
        mapEnabled = enabled
        UserDefaults.standard.set(enabled, forKey: "widePositionMap")
        resetMap()
        flush()
    }

    func setMainlandCorrection(_ enabled: Bool) {
        mainlandCorrection = enabled
        positionMap.mainlandCorrection = enabled
        UserDefaults.standard.set(enabled, forKey: "mapChinaCorrection")
        resetMap()
        flush()
    }

    private func measureMapThroughput(_ frame: MapTransfer) {
        let seconds = ProcessInfo.processInfo.systemUptime - frame.started
        guard frame.offset > 0, seconds >= 0.1 else { return }
        let rate = Double(frame.offset) / seconds
        let smoothed = min(rate, mapBytesPerSecond.map { ($0 + rate) / 2 } ?? rate)
        mapBytesPerSecond = smoothed
        positionMap.byteBudget = positionMap.highResolution ?
            Int(min(64000, max(24000, smoothed * 7.0))) :
            Int(min(40000, max(6000, smoothed * 3.8)))
        print("EX30 transfer: \(frame.offset)/\(frame.jpeg.count) B in \(Int(seconds * 1000)) ms")
    }

    private func resetMap() {
        positionMap.reset()
        pendingMarker = nil
        transfer = nil
        clearMapPending = mapReceiver != nil
        mapStatus = "等待定位"
    }

    private func stopLocation() {
        resetMap()
        if locationActive {
            locationActive = false
            location.stopUpdatingLocation()
            backgroundLocation?.invalidate()
            backgroundLocation = nil
            location.allowsBackgroundLocationUpdates = false
            motion.stopDeviceMotionUpdates()
            polling?.invalidate()
            polling = nil
        }
        latest = nil
        solarPoint = nil
        estimator.reset()
        lastOfferedPacket = nil
        lastOfferedAt = 0
    }

    private func startMotion() {
        guard motion.isDeviceMotionAvailable,
              CMMotionManager.availableAttitudeReferenceFrames().contains(.xTrueNorthZVertical)
        else { return }

        motion.deviceMotionUpdateInterval = 0.04
        motion.startDeviceMotionUpdates(using: .xTrueNorthZVertical, to: .main) { [weak self] sample, _ in
            self?.receiveMotion(sample)
        }
    }

    private func receiveMotion(_ data: CMDeviceMotion?) {
        guard locationActive else { return }
        let now = ProcessInfo.processInfo.systemUptime
        guard let data, (0..<360).contains(data.heading),
              data.magneticField.accuracy == .medium || data.magneticField.accuracy == .high else {
            estimator.observeMotion(nil, now: now)
            return
        }

        // Core Motion's true-north frame is north, west and up. Apply the
        // transpose of the attitude matrix to the device-frame acceleration.
        let matrix = data.attitude.rotationMatrix
        let acceleration = data.userAcceleration
        let gravity = data.gravity
        let rotation = data.rotationRate
        let downAlignment = -(matrix.m13 * gravity.x + matrix.m23 * gravity.y + matrix.m33 * gravity.z)
        let north = 9.80665 * (matrix.m11 * acceleration.x + matrix.m21 * acceleration.y +
                              matrix.m31 * acceleration.z)
        let west = 9.80665 * (matrix.m12 * acceleration.x + matrix.m22 * acceleration.y +
                             matrix.m32 * acceleration.z)
        let up = 9.80665 * (matrix.m13 * acceleration.x + matrix.m23 * acceleration.y +
                           matrix.m33 * acceleration.z)
        let rotationRate = hypot(hypot(rotation.x, rotation.y), rotation.z)
        guard downAlignment >= 0.95, hypot(north, west) < 10, abs(up) < 3.5, rotationRate < 1.15 else {
            estimator.observeMotion(nil, now: now)
            return
        }
        let yawRate = matrix.m13 * rotation.x + matrix.m23 * rotation.y + matrix.m33 * rotation.z
        estimator.observeMotion(MotionReading(timestamp: data.timestamp, north: north, west: west,
                                             yawRate: yawRate), now: now)
    }

    private func refreshTelemetry() {
        guard locationActive, hasConfirmedConnection else { return }
        let packet = reading(at: .now)
        let status = packet.isEstimated ? "GPS 中断 · 短时估算" :
            packet.speedCMS != nil ? "正在接收定位" : "等待有效定位"
        if status != locationStatus {
            locationStatus = status
        }
        let now = ProcessInfo.processInfo.systemUptime
        // Keep a constant estimate alive across a delayed timer tick while the
        // board continues to expire lost estimate packets in 900 ms.
        let refreshAfter: TimeInterval = packet.isEstimated ? 0.40 : 0.90
        if packet != lastOfferedPacket || now - lastOfferedAt >= refreshAfter {
            lastOfferedAt = now
            lastOfferedPacket = packet
            offerLatest()
        }
    }

    private func updateLocationAuthorization() {
        guard hasConfirmedConnection else { return }
        let authorization = location.authorizationStatus
        switch authorization {
        case .notDetermined:
            let wasActive = locationActive
            stopLocation()
            if wasActive { offerLatest() }
            guard UIApplication.shared.applicationState == .active else {
                locationStatus = "打开 App 以授权定位"
                return
            }
            locationStatus = "等待定位授权"
            location.requestWhenInUseAuthorization()
        case .restricted, .denied:
            stopLocation()
            locationStatus = "请在设置里允许定位"
            offerLatest()
        case .authorizedAlways, .authorizedWhenInUse:
            guard location.accuracyAuthorization == .fullAccuracy else {
                stopLocation()
                locationStatus = "请在设置里开启精确位置"
                offerLatest()
                return
            }
            guard !locationActive else { return }
            // When In Use permits an existing session to continue in the background.
            guard authorization == .authorizedAlways || UIApplication.shared.applicationState != .background else {
                locationStatus = "仪表已连接，打开 App 以恢复定位"
                return
            }
            locationStatus = "正在获取定位"
            location.allowsBackgroundLocationUpdates = true
            locationActive = true
            if UIApplication.shared.applicationState != .background {
                backgroundLocation = CLBackgroundActivitySession()
            }
            location.startUpdatingLocation()
            startMotion()
            let timer = Timer(timeInterval: 0.25, repeats: true) { [weak self] _ in
                self?.refreshTelemetry()
            }
            polling = timer
            RunLoop.main.add(timer, forMode: .common)
        @unknown default:
            stopLocation()
            locationStatus = "定位权限不可用"
            offerLatest()
        }
    }

    func locationManagerDidChangeAuthorization(_ manager: CLLocationManager) {
        updateLocationAuthorization()
    }

    func locationManager(_ manager: CLLocationManager, didUpdateLocations locations: [CLLocation]) {
        guard hasConfirmedConnection, locationActive, let position = locations.last else { return }
        if let latest, position.timestamp <= latest.timestamp { return }
        let measurement = GPSMeasurement(timestamp: position.timestamp,
                                horizontalAccuracy: position.horizontalAccuracy,
                                speed: position.speed, speedAccuracy: position.speedAccuracy,
                                course: position.course, courseAccuracy: position.courseAccuracy)
        latest = measurement
        let now = Date.now
        if position.horizontalAccuracy >= 0, position.horizontalAccuracy < 5000,
           abs(now.timeIntervalSince(position.timestamp)) < 90, CLLocationCoordinate2DIsValid(position.coordinate) {
            let first = solarPoint == nil
            solarPoint = position.coordinate
            synchronizeClock(force: first)
        }
        let uptime = ProcessInfo.processInfo.systemUptime
        let packet = measurement.packet(at: now)
        if packet.speedCMS != nil {
            estimator.observeGPS(packet, fixTime: uptime - max(0, now.timeIntervalSince(position.timestamp)),
                                 now: uptime)
        }
        refreshTelemetry()
        if mapReceiver != nil, mapEnabled, !probeMap {
            positionMap.update(position, theme: theme, canSend: transfer == nil)
        }
    }

    func locationManager(_ manager: CLLocationManager, didFailWithError error: Error) {
        guard hasConfirmedConnection, locationActive else { return }
        if (error as? CLError)?.code == .denied {
            updateLocationAuthorization()
        } else {
            latest = nil
            if (error as? CLError)?.code != .locationUnknown {
                estimator.reset()
            }
            refreshTelemetry()
        }
    }

    func centralManagerDidUpdateState(_ manager: CBCentralManager) {
        guard running else { return }
        if manager.state != .poweredOn {
            clearConnection()
        }
        switch manager.state {
        case .poweredOn: connectOrScan(using: manager)
        case .poweredOff: linkStatus = "请打开蓝牙"
        case .unauthorized: linkStatus = "请在设置里允许蓝牙"
        case .unsupported: linkStatus = "设备不支持低功耗蓝牙"
        case .unknown, .resetting: linkStatus = "正在启动蓝牙"
        @unknown default: linkStatus = "蓝牙不可用"
        }
    }

    private func connectOrScan(using manager: CBCentralManager) {
        guard running, board == nil, manager.state == .poweredOn else { return }
        if !scanNext, let knownBoardID,
           let peripheral = manager.retrievePeripherals(withIdentifiers: [knownBoardID]).first {
            connect(peripheral, using: manager)
            linkStatus = "等待仪表重新连接"
            return
        }
        scanAt = uptime
        linkStatus = "正在查找 EX30 GPS"
        manager.scanForPeripherals(withServices: [serviceID])
    }

    func centralManager(_ manager: CBCentralManager, didDiscover peripheral: CBPeripheral,
                        advertisementData: [String: Any], rssi RSSI: NSNumber) {
        guard running, board == nil, manager.state == .poweredOn else { return }
        guard knownBoardID == nil || knownBoardID == peripheral.identifier else { return }
        connect(peripheral, using: manager)
    }

    private func connect(_ peripheral: CBPeripheral, using manager: CBCentralManager) {
        reconnect?.cancel()
        reconnect = nil
        manager.stopScan()
        connectingAt = uptime
        board = peripheral
        peripheral.delegate = self
        linkStatus = "正在连接仪表"
        manager.connect(peripheral)
    }

    func centralManager(_ manager: CBCentralManager, didConnect peripheral: CBPeripheral) {
        guard running, peripheral == board else {
            manager.cancelPeripheralConnection(peripheral)
            return
        }
        connectingAt = nil
        discoveringAt = uptime
        linkStatus = knownBoardID == nil ? "初次连接时，请输入仪表显示的六位码" : "正在恢复仪表服务"
        peripheral.discoverServices([serviceID])
    }

    func centralManager(_ manager: CBCentralManager, didFailToConnect peripheral: CBPeripheral,
                        error: Error?) {
        guard running, peripheral == board else { return }
        scanNext = true
        clearConnection()
        scheduleReconnect(using: manager)
    }

    func centralManager(_ manager: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral,
                        error: Error?) {
        guard running, peripheral == board else { return }
        scanNext = !didWriteToBoard
        clearConnection()
        if scanNext { scheduleReconnect(using: manager) }
        else { connectOrScan(using: manager) }
    }

    private func scheduleReconnect(using manager: CBCentralManager) {
        reconnect?.cancel()
        linkStatus = "连接中断，正在重连"
        let work = DispatchWorkItem { [weak self, weak manager] in
            guard let manager else { return }
            self?.reconnect = nil
            self?.connectOrScan(using: manager)
        }
        reconnect = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 1, execute: work)
    }

    private func clearConnection() {
        reconnect?.cancel()
        reconnect = nil
        pairingRetry?.cancel()
        pairingRetry = nil
        pairingRetryCount = 0
        connectingAt = nil
        discoveringAt = nil
        writingAt = nil
        clockPending = nil
        lastClockMinute = nil
        legacyClock = false
        askTraffic = false
        trafficChecked = false
        observedProbe = false
        board?.delegate = nil
        board = nil
        receiver = nil
        mapReceiver = nil
        statusTimer?.invalidate()
        statusTimer = nil
        readingAt = nil
        controlReceiver = nil
        remote = nil
        finishControl(nil)
        probeMap = false
        positionMap.highResolution = false
        mapBytesPerSecond = nil
        positionMap.byteBudget = 16_000
        wideBoard = false
        writePending = false
        inFlight = nil
        themePending = false
        themeFeedback = nil
        measuredOnLink = false
        didWriteToBoard = false
        stopLocation()
        locationStatus = running ? Self.waitingForBoard : "已停止"
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard running, peripheral == board else { return }
        guard error == nil, let service = peripheral.services?.first(where: { $0.uuid == serviceID }) else {
            linkStatus = "仪表服务不可用"
            central?.cancelPeripheralConnection(peripheral)
            return
        }
        peripheral.discoverCharacteristics([receiverID, mapID, controlID], for: service)
    }

    func peripheral(_ peripheral: CBPeripheral, didModifyServices invalidatedServices: [CBService]) {
        guard running, peripheral == board, invalidatedServices.contains(where: { $0.uuid == serviceID }) else { return }
        // No stale handles or queued operations survive a GATT schema change.
        linkStatus = "正在重新连接升级后的仪表"
        central?.cancelPeripheralConnection(peripheral)
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService,
                    error: Error?) {
        guard running, peripheral == board else { return }
        guard error == nil, let characteristic = service.characteristics?.first(where: {
            $0.uuid == receiverID && $0.properties.contains(.write)
        }) else {
            linkStatus = "仪表接收接口不可用"
            central?.cancelPeripheralConnection(peripheral)
            return
        }
        mapReceiver = service.characteristics?.first { $0.uuid == mapID && $0.properties.contains(.write) }
        controlReceiver = service.characteristics?.first {
            $0.uuid == controlID && $0.properties.contains([.read, .write])
        }
        if let mapReceiver {
            print("EX30 map link: ATT payload \(peripheral.maximumWriteValueLength(for: .withoutResponse)), bulk \(mapReceiver.properties.contains(.writeWithoutResponse))")
        }
        wideBoard = mapReceiver != nil
        receiver = characteristic
        offerLatest()
    }

    private func offerLatest() {
        writePending = true
        flush()
    }

    private func retryPairingWrite(to peripheral: CBPeripheral) {
        // The first protected write can fail while the user enters the passkey.
        guard pairingRetryCount < 20 else {
            central?.cancelPeripheralConnection(peripheral)
            return
        }
        pairingRetryCount += 1
        let work = DispatchWorkItem { [weak self, weak peripheral] in
            guard let self, let peripheral, running, peripheral == board,
                  peripheral.state == .connected, !didWriteToBoard else { return }
            pairingRetry = nil
            offerLatest()
        }
        pairingRetry = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 1.5, execute: work)
    }

    private func flush() {
        guard running, inFlight == nil, let board, let receiver, board.state == .connected else { return }
        let message: Outbound
        var destination = receiver
        if didWriteToBoard, let controlReceiver, let bytes = queuedControl {
            queuedControl = nil
            destination = controlReceiver
            message = .control(bytes)
        } else if didWriteToBoard, let controlReceiver, let bytes = clockPending {
            clockPending = nil
            destination = controlReceiver
            message = .clock(bytes)
        } else if didWriteToBoard, let controlReceiver, askTraffic {
            askTraffic = false
            destination = controlReceiver
            message = .trafficCapability
        } else if didWriteToBoard && themePending {
            themePending = false
            message = .theme(theme)
        } else if writePending {
            writePending = false
            let packet = reading(at: .now)
            message = .telemetry(packet.isEstimated && !measuredOnLink ? .noFix : packet)
        } else if didWriteToBoard, let mapReceiver, probeMap {
            // V0.4 returns an ATT error for unknown operations. That is a
            // successful legacy negotiation, not a failed connection.
            destination = mapReceiver
            message = .map(Data([4]))
        } else if didWriteToBoard, mapReceiver != nil, controlReceiver == nil,
                  requestedRefresh != board.identifier {
            // Old screens reject the probe harmlessly. An upgraded R3 can
            // invalidate the bonded phone's old service cache once per session.
            requestedRefresh = board.identifier
            message = .refreshServices
        } else if didWriteToBoard, let mapReceiver, clearMapPending {
            clearMapPending = false
            destination = mapReceiver
            message = .map(Data([mapEnabled ? 0 : 3]))
        } else if didWriteToBoard, let mapReceiver, mapEnabled, let marker = pendingMarker {
            pendingMarker = nil
            destination = mapReceiver
            message = .map(marker)
        } else if didWriteToBoard, let mapReceiver, mapEnabled, transfer != nil {
            let payload = min(board.maximumWriteValueLength(for: .withResponse),
                              board.maximumWriteValueLength(for: .withoutResponse))
            destination = mapReceiver
            // Confirm boundaries, stream the body using the controller's credits.
            let bulk = mapReceiver.properties.contains(.writeWithoutResponse)
            var queued = 0
            while true {
                if bulk, let frame = transfer, frame.offset > 0,
                   !board.canSendWriteWithoutResponse, Date.now.timeIntervalSince(frame.fix) < 15 {
                    return
                }
                guard let bytes = transfer?.next(maximum: payload, now: .now) else {
                    if let frame = transfer { measureMapThroughput(frame) }
                    mapStatus = "传输超时，等待下一张地图"
                    transfer = nil
                    return
                }
                if bytes.first == 1 || bytes.first == 6 || transfer?.finished == true || !bulk {
                    message = .map(bytes)
                    break
                }
                board.writeValue(bytes, for: destination, type: .withoutResponse)
                queued += 1
                if queued == 12 {
                    DispatchQueue.main.async { [weak self] in self?.flush() }
                    return
                }
            }
        } else {
            return
        }
        writingAt = uptime
        inFlight = message
        board.writeValue(message.data, for: destination, type: .withResponse)
    }

    func peripheralIsReady(toSendWriteWithoutResponse peripheral: CBPeripheral) {
        if peripheral == board { flush() }
    }

    func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic,
                    error: Error?) {
        guard running, peripheral == board,
              let sent = inFlight else { return }
        let expected: CBUUID
        switch sent {
        case .map: expected = mapID
        case .control, .clock, .trafficCapability: expected = controlID
        default: expected = receiverID
        }
        guard characteristic.uuid == expected,
              characteristic === receiver || characteristic === controlReceiver || characteristic === mapReceiver else { return }
        writingAt = nil
        inFlight = nil
        switch sent {
        case .trafficCapability:
            // Older R3 versions reject this read-format negotiation harmlessly.
            refreshRemote()
        case .clock:
            if error == nil && !trafficChecked {
                trafficChecked = true
                askTraffic = true
            }
            if let error {
                let err = error as NSError
                if err.domain == CBATTErrorDomain && err.code == 13 {
                    // R3 0.5.5/0.5.6 only accept six-byte commands.
                    legacyClock = true
                    clockPending = nil
                    themePending = true
                } else {
                    themeFeedback = "仪表未确认时间和底色，稍后重试"
                }
            } else if clockPending == nil {
                themeFeedback = themeChoice == .automatic ? nil : "已固定为\(theme.title)，选择日出日落可恢复自动"
            }
            refreshRemote()
        case .refreshServices:
            break
        case .control:
            if error != nil { finishControl("仪表未接收操作，请重试") }
            // A write only confirms receipt. Display the state applied by the board.
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.18) { [weak self] in
                self?.refreshRemote()
            }
        case let .map(bytes):
            if bytes.first == 4 {
                probeMap = false
                positionMap.highResolution = error == nil
                positionMap.byteBudget = error == nil ? 56000 : 16000
                mapStatus = error == nil ? "高清地图 880 × 416 · 等待定位" : "等待定位"
            } else if bytes.first == 5 {
                if error != nil { positionMap.invalidateMarker() }
            } else if let error {
                transfer = nil
                mapStatus = "仪表未确认地图 · \((error as NSError).code)"
            } else if bytes.first == 2, transfer?.finished == true {
                if let frame = transfer {
                    measureMapThroughput(frame)
                    if let pin = frame.marker { positionMap.confirmed(pin.id) }
                }
                transfer = nil
                mapStatus = positionMap.highResolution ? "高清地图 880 × 416 · 已发送" : "地图已发送"
            }
        case let .theme(applied):
            if applied == theme {
                themeFeedback = error == nil ? "仪表已切换为\(applied.title)" : "仪表未确认底色，请检查固件版本"
            }
        case let .telemetry(packet):
            if error == nil {
                lastHeartbeat = uptime
                if !didWriteToBoard {
                    didWriteToBoard = true
                    discoveringAt = nil
                    scanNext = false
                    knownBoardID = peripheral.identifier
                    synchronizeClock(force: true)
                    probeMap = mapReceiver != nil
                    clearMapPending = mapReceiver != nil
                    startRemote()
                    updateLocationAuthorization()
                }
                measuredOnLink = measuredOnLink || (packet.speedCMS != nil && !packet.isEstimated)
                linkStatus = "已连接 EX30 GPS"
            } else {
                linkStatus = didWriteToBoard ? "仪表未确认数据" : "等待配对确认"
                if !didWriteToBoard {
                    retryPairingWrite(to: peripheral)
                    return
                }
                if uptime - lastHeartbeat > 10 { rescan(); return }
            }
        }
        flush()
    }
}
