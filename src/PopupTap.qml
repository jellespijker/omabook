import QtQuick

// A tap on something in a popup, such as an entry of a list: the press is
// its own. A plain TapHandler takes it only passively, and the tap then
// also reaches what is under the popup: a click on a menu entry selected
// the book beneath it, and the command ran on that one (#322). A finger
// that moves on still scrolls the list.
TapHandler {
    gesturePolicy: TapHandler.WithinBounds
}
