import SwiftUI

@main
struct EX30GPSApp: App {
    @Environment(\.scenePhase) private var scenePhase
    @StateObject private var bridge = Bridge()

    var body: some Scene {
        WindowGroup {
            NavigationStack {
                ScrollView {
                VStack(alignment: .leading, spacing: 18) {
                    if bridge.locationActive {
                        TimelineView(.periodic(from: .now, by: 1)) { context in
                            readings(bridge.reading(at: context.date))
                        }
                    } else {
                        readings(.noFix)
                    }
                    Divider()
                    HStack {
                        VStack(alignment: .leading, spacing: 6) {
                            Label(bridge.linkStatus, systemImage: "dot.radiowaves.left.and.right")
                            Label(bridge.locationStatus, systemImage: "location")
                                .foregroundStyle(.secondary)
                        }
                        .font(.subheadline)
                        Spacer()
                        Button(bridge.running ? "停止发送" : "开始发送") {
                            if bridge.running { bridge.stop() } else { bridge.start() }
                        }
                        .buttonStyle(.borderedProminent)
                        .fixedSize(horizontal: true, vertical: false)
                    }
                    if bridge.running {
                        Button("重新搜索仪表", systemImage: "arrow.clockwise") { bridge.rescan() }
                            .font(.subheadline)
                    }
                    if let state = bridge.remote {
                        InstrumentPanel(bridge: bridge, state: state)
                    } else if let message = bridge.remoteMessage {
                        Text(message).font(.footnote).foregroundStyle(.secondary)
                    } else if !bridge.wideBoard {
                        Text("首次连接时，在 iPhone 的蓝牙配对弹窗里输入仪表显示的六位码。")
                            .font(.footnote).foregroundStyle(.secondary)
                    }
                    VStack(alignment: .leading, spacing: 8) {
                        Text("仪表底色").font(.subheadline)
                        Picker("仪表底色", selection: Binding(get: { bridge.themeChoice }, set: bridge.setTheme)) {
                            ForEach(ThemeChoice.allCases, id: \.self) { theme in
                                Text(theme.title).tag(theme)
                            }
                        }
                        .pickerStyle(.segmented)
                        if bridge.themeChoice == .automatic {
                            Text(bridge.solarDetail).font(.footnote).foregroundStyle(.secondary)
                        }
                        if let feedback = bridge.themeFeedback {
                            Text(feedback).font(.footnote).foregroundStyle(.secondary)
                        }
                    }
                    if bridge.wideBoard {
                        Toggle(bridge.remote == nil ? "在仪表显示苹果位置地图" : "向仪表发送苹果地图", isOn: Binding(get: { bridge.mapEnabled },
                                                                 set: bridge.setMapEnabled))
                        if bridge.mapEnabled {
                            Text(bridge.mapStatus).font(.footnote).foregroundStyle(.secondary)
                            Toggle("中国大陆地图校正", isOn: Binding(get: { bridge.mainlandCorrection },
                                                            set: bridge.setMainlandCorrection))
                            Text("在中国大陆，若关闭后位置更准确，请保持关闭。境外请关闭。")
                                .font(.footnote).foregroundStyle(.secondary)
                        }
                    }
                    if let report = bridge.lastTraffic, bridge.remote?.traffic?.active != true,
                       bridge.remote?.traffic?.finished != true {
                        Divider()
                        DisclosureGroup("最近一次监听报告") {
                            VStack(alignment: .leading, spacing: 12) {
                                Text(report).font(.footnote).textSelection(.enabled)
                                ShareLink(item: report) { Label("分享报告", systemImage: "square.and.arrow.up") }
                            }
                            .padding(.top, 8)
                            .frame(maxWidth: .infinity, alignment: .leading)
                        }
                        .font(.subheadline)
                    }
                    Spacer(minLength: 0)
                }
                .padding(18)
                }
                .navigationTitle("EX30 GPS")
                .navigationBarTitleDisplayMode(.inline)
            }
            .onChange(of: scenePhase) { _, phase in
                if phase == .active {
                    bridge.appDidBecomeActive()
                } else if phase == .background {
                    bridge.appDidEnterBackground()
                }
            }
        }
    }

    private func readings(_ packet: GPSPacket) -> some View {
        HStack(spacing: 22) {
            metric(packet.isEstimated ? "车速（估算）" : "车速",
                   packet.speedKMH.map { "\($0)" } ?? "—", "km/h")
            metric("行驶方向", packet.courseDegrees.map { "\($0)" } ?? "—", "°")
        }
    }

    private func metric(_ title: String, _ value: String, _ unit: String) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(title)
                .foregroundStyle(.secondary)
            HStack(alignment: .firstTextBaseline, spacing: 4) {
                Text(value).font(.system(size: 42, weight: .light)).monospacedDigit()
                Text(unit).font(.subheadline).foregroundStyle(.secondary)
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .accessibilityElement(children: .combine)
    }
}

private struct InstrumentPanel: View {
    @ObservedObject var bridge: Bridge
    let state: R3Status

    var body: some View {
        VStack(alignment: .leading, spacing: 15) {
            HStack {
                Label("R3 仪表", systemImage: "rectangle.inset.filled")
                    .font(.headline)
                Spacer()
                if bridge.remoteBusy {
                    ProgressView().controlSize(.small)
                } else {
                    Text("已同步").font(.caption).foregroundStyle(.secondary)
                }
            }
            HStack(spacing: 6) {
                page(.drive, icon: "car.fill")
                page(.map, icon: "map.fill")
                page(.history, icon: "chart.xyaxis.line")
                page(.battery, icon: "battery.75percent")
            }
            if let front = state.frontView {
                VStack(alignment: .leading, spacing: 8) {
                    Label("驾驶视角", systemImage: "car.side").font(.subheadline)
                    Picker("驾驶视角", selection: Binding(get: { front },
                            set: { bridge.control(.view($0)) })) {
                        Text("车尾俯视").tag(false)
                        Text("侧前方 45°").tag(true)
                    }
                    .pickerStyle(.segmented)
                    .disabled(bridge.remoteBusy)
                }
            }
            if !state.stationary {
                Text("OBD 车速为零时可打开电池详情。")
                    .font(.footnote).foregroundStyle(.secondary)
            }
            if state.page == .map && !bridge.mapEnabled {
                Text("请打开下方的地图发送开关。").font(.footnote).foregroundStyle(.secondary)
            }
            VStack(alignment: .leading, spacing: 8) {
                Label("画面亮度", systemImage: "sun.max").font(.subheadline)
                Picker("画面亮度", selection: Binding(get: { state.brightness },
                       set: { bridge.control(.brightness($0)) })) {
                    ForEach(R3Status.levels, id: \.self) { level in
                        Text("\(level)%").tag(level)
                    }
                }
                .pickerStyle(.segmented)
                .disabled(bridge.remoteBusy)
            }
            Divider()
            HStack {
                VStack(alignment: .leading, spacing: 4) {
                    Text("vLinker MC+").font(.subheadline.weight(.medium))
                    HStack(spacing: 6) {
                        Circle().fill(state.link == .live ? Color.green : state.link.active ? .orange : .secondary)
                            .frame(width: 7, height: 7)
                        Text(state.traffic?.active == true ? "测试中 · 已暂停轮询" : state.link.title)
                            .font(.footnote).foregroundStyle(.secondary)
                    }
                }
                Spacer()
                if state.traffic?.active != true {
                    Button(state.link.button) { bridge.control(.adapter(!state.link.active)) }
                        .buttonStyle(.bordered)
                        .disabled(bridge.remoteBusy || state.link == .starting || state.link == .unavailable)
                }
            }
            if let test = state.traffic {
                Divider()
                TrafficPanel(bridge: bridge, state: state, test: test)
            }
            if let message = bridge.remoteMessage {
                Text(message).font(.footnote).foregroundStyle(.orange)
            }
        }
        .padding(14)
        .background(Color(uiColor: .secondarySystemBackground), in: RoundedRectangle(cornerRadius: 18))
    }

    private func page(_ page: R3Page, icon: String) -> some View {
        let selected = state.page == page
        return Button {
            bridge.control(.page(page))
        } label: {
            VStack(spacing: 6) {
                Image(systemName: icon).font(.system(size: 18, weight: .medium))
                    .frame(height: 21)
                Text(page.title).font(.caption).lineLimit(1).minimumScaleFactor(0.8)
            }
            .padding(.vertical, 10)
            .frame(maxWidth: .infinity)
            .foregroundStyle(selected ? Color.white : Color.primary)
            .background(selected ? Color.accentColor : Color(uiColor: .tertiarySystemBackground),
                        in: RoundedRectangle(cornerRadius: 12))
        }
        .buttonStyle(.plain)
        .disabled(bridge.remoteBusy || (page == .battery && !state.stationary))
        .opacity(page == .battery && !state.stationary ? 0.4 : 1)
        .accessibilityAddTraits(selected ? .isSelected : [])
    }
}

private struct TrafficPanel: View {
    @ObservedObject var bridge: Bridge
    let state: R3Status
    let test: TrafficReport
    @State private var confirming = false

    private var canStart: Bool { state.link == .live && state.stationary && !test.active }
    private var message: String {
        if test.active || test.finished { return test.note }
        if state.link != .live { return "请先连接 MC+，等仪表显示 OBD。" }
        if !state.stationary { return "仅在 OBD 车速为 0 km/h 时可用。" }
        return test.note
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Label(test.title, systemImage: "waveform.path.ecg").font(.subheadline.weight(.semibold))
            if test.active {
                ProgressView(value: Double(test.elapsed), total: 30)
            }
            if test.phase != .idle {
                HStack(spacing: 8) {
                    metric("有效帧", String(test.total))
                    metric("不同 ID", test.distinct == 255 ? "255+" : String(test.distinct))
                    metric("未识别行", test.rejected == 255 ? "255+" : String(test.rejected))
                }
                HStack(spacing: 8) {
                    ForEach(0..<3, id: \.self) { i in
                        let count = test.bins[i]
                        let value = count > 0 || test.elapsed > 10*i ? String(count) : "—"
                        metric("\(10*i)–\(10*i+10) 秒", value)
                    }
                }
            }
            Text(message).font(.footnote).foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
            HStack {
                if test.active {
                    Button("停止监听", role: .destructive) { bridge.control(.traffic(false)) }
                        .buttonStyle(.bordered)
                        .disabled(bridge.remoteBusy || test.phase == .stopping)
                } else {
                    Button(test.finished ? "重新测试 30 秒" : "开始监听 30 秒") { confirming = true }
                        .buttonStyle(.borderedProminent)
                        .disabled(!canStart || bridge.remoteBusy)
                        .confirmationDialog("确认已停车并挂 P 挡", isPresented: $confirming,
                                            titleVisibility: .visible) {
                            Button("已挂 P 挡，开始监听") { bridge.control(.traffic(true)) }
                                .disabled(!canStart || bridge.remoteBusy)
                            Button("取消", role: .cancel) {}
                        } message: {
                            Text("请保持车辆静止、App 在前台。测试期间暂停 OBD 车速和电池查询，只统计可见报文。结束后请确认仪表已恢复 OBD 读数再出发。")
                        }
                    if test.finished {
                        Spacer()
                        ShareLink(item: test.summary) { Label("分享", systemImage: "square.and.arrow.up") }
                    }
                }
            }
        }
    }

    private func metric(_ name: String, _ number: String) -> some View {
        VStack(alignment: .leading, spacing: 3) {
            Text(name).font(.caption2).foregroundStyle(.secondary)
            Text(number).font(.system(.body, design: .rounded).weight(.medium)).monospacedDigit()
        }
        .lineLimit(1).minimumScaleFactor(0.75)
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}
