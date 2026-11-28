import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui

// The MSI MPG 491CQP on the bar: its brightness beside a sun icon, and
// the OLED Care state in the tooltip. The widget asks `lumen status --json`
// once a minute; hidden while lumen can't reach the
// monitor, so it only takes room when there's something to show.
BarWidget {
  id: root
  moduleName: "lumen.monitor"

  property bool online: false
  property int brightness: -1
  property string pixelShift: ""
  property int detectionsOn: 0

  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  // lumen prints its own numbers; still, keep anything else out of the bar.
  function percent(value) {
    var n = Number(value)
    return isFinite(n) && n >= 0 && n <= 100 ? Math.round(n) : -1
  }

  function refresh() {
    if (!statusProc.running) statusProc.running = true
  }

  visible: online
  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  Process {
    id: statusProc
    command: ["lumen", "status", "--json"]
    stdout: StdioCollector {
      waitForEnd: true
      onStreamFinished: {
        var raw = String(text || "").trim()
        // A status is well under a kilobyte; anything far bigger isn't one.
        if (!raw || raw.length > 16384) {
          root.online = false
          return
        }
        try {
          var status = JSON.parse(raw)
          var v = status.values || {}
          root.online = status.ok === true
          root.brightness = root.percent(v.brightness)
          root.pixelShift = ["slow", "normal", "fast"].indexOf(v.pixel_shift) >= 0 ? v.pixel_shift : ""
          var on = 0
          var detections = ["static_screen_detection", "multi_logo_detection", "taskbar_detection", "boundary_detection"]
          for (var i = 0; i < detections.length; i++)
            if (v[detections[i]] === "on") on++
          root.detectionsOn = on
        } catch (e) {
          root.online = false
        }
      }
    }
    // lumen exits 1 when it can't reach the monitor, and a missing lumen
    // leaves no output at all.
    onExited: function(exitCode) {
      if (exitCode !== 0) root.online = false
    }
  }

  Timer {
    interval: 60000
    running: true
    repeat: true
    triggeredOnStart: true
    onTriggered: root.refresh()
  }

  TextMetrics {
    id: labelMetrics
    font.family: button.fontFamily
    font.pixelSize: Style.bar.iconFont
    text: button.labelText
  }

  BarIconButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    text: "\u{f05a8}"
    slotSize: labelText !== ""
      ? Style.bar.iconCanvas + Style.space(4) + labelMetrics.advanceWidth
        + (Style.bar.statusSlot - Style.bar.iconSize) + Style.space(8)
      : Style.bar.statusSlot
    labelText: !root.vertical && root.brightness >= 0 ? Commons.I18n.formatNumber(root.brightness) + "%" : ""
    opacity: 0.9
    tooltipText: strings.t("tooltip")
      .arg(root.brightness >= 0 ? Commons.I18n.formatNumber(root.brightness) : "–")
      .arg(strings.t("pixelShift_" + (root.pixelShift || "unknown")))
      .arg(Commons.I18n.formatNumber(root.detectionsOn))
    // Only opens lumen: the window reads the monitor itself.
    onPressed: if (root.bar) root.bar.run("lumen open")
  }
}
