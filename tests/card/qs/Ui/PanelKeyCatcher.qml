import QtQuick

// The shell's catcher turns a card's keys into these signals. This one only
// holds what the card puts in it: the rig presses no keys.
FocusScope {
  signal moveRequested(int dx, int dy)
  signal activateRequested(int modifiers)
  signal returnRequested()
  signal closeRequested()
  signal tabRequested(int direction)
}
