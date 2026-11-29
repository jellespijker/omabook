import QtQuick
import QtQuick.Controls

// A check box whose caption may be longer than a narrow window: a check box's
// caption is one line as it comes, and this one wraps instead (#310).
CheckBox {
    id: box
    contentItem: Label {
        text: box.text
        font: box.font
        wrapMode: Text.Wrap
        verticalAlignment: Text.AlignVCenter
        opacity: box.enabled ? 1 : 0.5
        leftPadding: box.mirrored ? 0 : box.indicator.width + box.spacing
        rightPadding: box.mirrored ? box.indicator.width + box.spacing : 0
    }
}
