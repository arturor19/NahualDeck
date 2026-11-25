#pragma once

#include <QString>

class QWidget;

namespace firstloopcue {

/// Asks the deck `group` to put a saved loop of `beats` beats (4, 8 or 16) at the
/// good section of its track, in the hotcue with the 0 based index
/// `hotcueIndex`. Replaces the cue of that hotcue. If it is not possible, shows
/// a message to the user.
/// With `second` true the loop goes to the second good section instead of the first.
void request(const QString& group, int hotcueIndex, int beats, QWidget* pParent, bool second = false);

} // namespace firstloopcue
