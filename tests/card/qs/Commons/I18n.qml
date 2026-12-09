pragma Singleton
import QtQuick

// Numbers in Western digits, whatever the language.
QtObject {
  function formatNumber(value) { return String(value) }
}
