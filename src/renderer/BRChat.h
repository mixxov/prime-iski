// Black Russia / Prime Roleplay chat.
//
// The BR Android client implements its chat as a Compose overlay driven by a
// JSON protocol (see ChatViewModel.kt / ChatActionsWithJson.kt in the
// decompiled client):
//
//   server -> client   {"t": 2, "tx": [ {"text": "...", "type": 1|2|3, "name": "..."}, ... ]}
//   client -> server   {"t": 2, "tx": "the message text"}
//   client -> server   {"t": 1}                      (vote / "!" prefix action)
//
// The message "type" is ChatMessageTypeEnum:
//
//   MINE   = 1  -> the message was written by the local player
//   ENEMY  = 2  -> somebody else wrote it
//   MIDDLE = 3  -> a system/notification message
//
// On screen the BR client renders:
//
//   * ENEMY  -> "<name> <message>", aligned to the LEFT   (Alignment.CenterStart)
//   * MINE   -> "Вы <message>", aligned to the RIGHT      (Alignment.CenterEnd)
//   * MIDDLE -> just the message, centred                 (Alignment.Center)
//
//   * the name is coloured HTML (server sends e.g. "<font color=#ff0000>Nick</font>")
//   * the message bubble is black with rounded corners, the name sits on top
//   * name font size 12sp, message font size 14sp
//
// This module reproduces that behaviour inside the native renderer so the chat
// is part of the game HUD (drawn by the engine, not by an Android overlay),
// plus the JSON codec so the very same packets can be exchanged with a BR
// server once networking is available.

#ifndef REVC_BRCHAT_H
#define REVC_BRCHAT_H

#include <cstdint>
#include <string>
#include <vector>

namespace brchat {

enum class MessageType {
	Mine = 1,   // written by the local player
	Enemy = 2,  // written by somebody else
	Middle = 3, // system notification
};

struct Message {
	MessageType type = MessageType::Middle;
	std::string name;    // author, may carry HTML colour markup
	std::string text;    // the message itself
	uint32_t time = 0;   // ms timestamp of arrival
};

// ---------------------------------------------------------------------------
// Packet handling
// ---------------------------------------------------------------------------

// Parses a BR chat packet.
//
// Accepted shapes:
//   {"t":2,"tx":[{"text":"hi","type":2,"name":"Nick"}, ...]}   (server -> us)
//   {"t":2,"tx":"hi"}                                          (us -> server)
//   {"t":1}                                                    (vote)
//
// Returns true when the packet was understood. Incoming messages are
// appended to the log; outgoing text is reported through GetLastSent().
bool HandlePacket(const std::string &json);

// Text of the last message the player sent ("" if none since the last call).
const std::string &GetLastSent();
void ClearLastSent();

// ---------------------------------------------------------------------------
// Log
// ---------------------------------------------------------------------------

void AddMessage(MessageType type, const std::string &name, const std::string &text);
void Clear();

const std::vector<Message> &GetMessages();

// Maximum number of messages kept in the log (older ones are dropped).
extern const size_t MAX_MESSAGES;

// How long a message stays on screen, in ms.
extern const uint32_t MESSAGE_LIFETIME_MS;

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------

// Draws the chat overlay. Called from CHud::Draw().
void Draw();

// True while the chat input is open (the Android keyboard is up). While open
// the game keeps running but the chat box is drawn.
bool IsInputOpen();
void SetInputOpen(bool open);

// The text the player is currently typing (kept in the native side so the
// message survives an activity restart / keyboard flicker).
const std::string &GetInputText();
void SetInputText(const std::string &text);

} // namespace brchat

#endif //REVC_BRCHAT_H
