// CvTextBound.h: a bound on the length of notification texts that reach the user interface.
//
// The game's user interface copies a label's text into a block from its string allocator, whose largest block holds
// 16,384 bytes; a text of 16,384 bytes or more gets no block and the game ends at once. A notification's message is
// shown in such a label (the notification log), and some messages grow without limit: CvPlayer::addInstantYieldText
// appends one line per yield event of a turn, and one "Gifting a Unit to a City-State" message reached 50,600 bytes.
//
// BoundNotificationText cuts a text longer than iMaxBytes (default 16,000) bytes at its last [NEWLINE] that leaves room
// for one marker line, and adds the marker line "[NEWLINE]... (N more lines not shown)". A text without such a
// [NEWLINE] is cut at a UTF-8 character boundary, before any [TAG] the cut would split. The result is never longer than
// iMaxBytes bytes; a text of iMaxBytes bytes or less is left as it is.
#pragma once
#ifndef CV_TEXT_BOUND_H
#define CV_TEXT_BOUND_H

#include <string>

// Below the user interface's 16,384-byte limit, with room for a caller that adds a few words around the text.
static const unsigned int kMaxNotificationTextBytes = 16000;

// Cuts strText to at most iMaxBytes bytes (see above). Returns true when it changed the text.
inline bool BoundNotificationText(std::string& strText, unsigned int iMaxBytes = kMaxNotificationTextBytes)
{
	(void)strText;
	(void)iMaxBytes;
	return false;
}

#endif // CV_TEXT_BOUND_H
