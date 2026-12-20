import Foundation

enum R3Page: UInt8, CaseIterable {
    case drive, map, history, battery
    var title: String {
        switch self {
        case .drive: "驾驶"
        case .map: "地图"
        case .history: "车速历史"
        case .battery: "电池详情"
        }
    }
}

enum R3Link: UInt8 {
    case starting, unavailable, idle, scanning, linking, setup, live, missing, lost, noData, badAdapter
    var active: Bool { [.scanning, .linking, .setup, .live].contains(self) }
    var title: String {
        switch self {
        case .starting: "蓝牙启动中"
        case .unavailable: "蓝牙不可用"
        case .idle: "未连接"
        case .scanning: "正在搜索"
        case .linking: "正在连接"
        case .setup: "正在初始化"
        case .live: "已连接"
        case .missing: "未找到设备"
        case .lost: "连接中断"
        case .noData: "未收到数据"
        case .badAdapter: "请检查适配器"
        }
    }
    var button: String {
        switch self {
        case .scanning: "取消搜索"
        case .linking, .setup: "取消连接"
        case .live: "断开"
        case .missing, .lost, .noData, .badAdapter: "重试"
        default: "连接"
        }
    }
}

struct R3Status: Equatable {
    static let levels = [25, 50, 75, 100]
    let page: R3Page
    let brightness: Int
    let link: R3Link
    let stationary: Bool
    let sequence: UInt16
    let result: UInt8
    let frontView: Bool?
    let traffic: TrafficReport?

    init?(_ data: Data) {
        let b = [UInt8](data)
        guard b.count == 9 || ((b.count == 10 || b.count == 20) && b[9] <= 1), b[0] == 0x52, b[1] == 1,
              let current = R3Page(rawValue: b[2]), Self.levels.contains(Int(b[3])),
              let state = R3Link(rawValue: b[4]), b[5] <= 1, b[8] <= 2 else { return nil }
        page = current
        brightness = Int(b[3])
        link = state
        stationary = b[5] == 1
        sequence = UInt16(b[6]) | UInt16(b[7]) << 8
        result = b[8]
        frontView = b.count >= 10 ? b[9] == 1 : nil
        traffic = b.count == 20 ? TrafficReport(Array(b[10...])) : nil
        if b.count == 20 && traffic == nil { return nil }
    }
}

enum R3Action {
    case page(R3Page), brightness(Int), adapter(Bool), view(Bool), traffic(Bool)
    func packet(for state: R3Status, sequence: UInt16) -> Data? {
        guard sequence != 0 else { return nil }
        let operation: UInt8
        let value: UInt8
        switch self {
        case let .page(page):
            guard page != state.page, page != .battery || state.stationary else { return nil }
            operation = 1
            value = page.rawValue
        case let .brightness(level):
            guard R3Status.levels.contains(level), level != state.brightness else { return nil }
            operation = 2
            value = UInt8(level)
        case let .view(front):
            guard let old = state.frontView, old != front || state.page != .drive else { return nil }
            operation = 4
            value = front ? 1 : 0
        case let .traffic(start):
            guard let test = state.traffic, start != test.active else { return nil }
            if start && (!state.stationary || state.link != .live) { return nil }
            operation = 5
            value = start ? 1 : 0
        case let .adapter(start):
            guard state.traffic?.active != true, state.link != .starting, state.link != .unavailable, state.link.active != start else { return nil }
            operation = 3
            value = start ? 1 : 0
        }
        return Data([0x52, 1, operation, value, UInt8(truncatingIfNeeded: sequence), UInt8(sequence >> 8)])
    }
}

struct TrafficReport: Equatable {
    enum Phase: UInt8 {
        case idle, preparing, listening, stopping, complete, cancelled, unsupported, overflow
        case disconnected, invalid, noZeroSpeed, noPrompt
    }
    let phase: Phase
    let elapsed: Int
    let bins: [Int]
    let distinct: Int
    let rejected: Int
    var total: Int { bins.reduce(0, +) }
    var active: Bool { [.preparing, .listening, .stopping].contains(phase) }
    var finished: Bool { phase != .idle && !active }

    init?(_ bytes: [UInt8]) {
        guard bytes.count == 10, let phase = Phase(rawValue: bytes[0]), bytes[1] <= 30,
              phase != .complete || bytes[1] == 30 else { return nil }
        self.phase = phase
        elapsed = Int(bytes[1])
        bins = [2, 4, 6].map { Int(bytes[$0]) + Int(bytes[$0+1]) * 256 }
        distinct = Int(bytes[8])
        rejected = Int(bytes[9])
        guard distinct <= total else { return nil }
    }

    var title: String {
        switch phase {
        case .idle: "30 秒被动监听"
        case .preparing: "正在确认 MC+ 静默设置"
        case .listening: "正在监听 · 剩余 \(30-elapsed) 秒"
        case .stopping: "正在停止监听"
        case .complete: total > 0 ? "已收到 CAN 报文" : rejected > 0 ? "未识别出有效帧" : "30 秒内未观察到报文"
        case .cancelled: "已取消监听"
        case .unsupported: "MC+ 未接受监听设置"
        case .overflow: "接收缓冲区已满"
        case .disconnected: "MC+ 连接中断"
        case .invalid: "监听异常或提前结束"
        case .noZeroSpeed: "未确认停车状态"
        case .noPrompt: "MC+ 未确认退出"
        }
    }

    var note: String {
        switch phase {
        case .idle: return "只统计当前诊断口可见的帧，不保存原始内容。"
        case .preparing, .stopping: return "请保持 P 挡，等待仪表确认。"
        case .listening: return "车速和电量查询已暂停。请保持 P 挡，保持 App 在前台。"
        case .complete:
            if total > 0 { return "当前接口有可见流量，尚不能判断是否包含车门状态。" }
            if rejected > 0 { return "收到内容但格式不匹配，不能判定接口无流量。" }
            return "本次未看到广播，可能受网关、适配器或车辆状态影响。"
        case .overflow: return "仅显示已收到的部分计数，不用于估计总流量。"
        case .noPrompt: return "未恢复轮询。请在停车时检查 MC+，再手动重新连接。"
        case .unsupported: return "适配器未确认必要命令。请检查 MC+ 型号与固件。"
        case .noZeroSpeed: return "等待 OBD 车速稳定在 0 km/h 后再试。"
        default: return "本次数据不完整。请检查 MC+ 状态后再试。"
        }
    }

    var summary: String {
        let parts = bins.map(String.init).joined(separator: " / ")
        return "EX30 · MC+ 被动监听\n\(title) · 已监听 \(elapsed) 秒\n有效帧 \(total) · 不同 ID \(distinct)\(distinct == 255 ? "+" : "") · 未识别 \(rejected)\(rejected == 255 ? "+" : "")\n每 10 秒帧数（未覆盖时段记 0）\n\(parts)\n\(note)"
    }
}
