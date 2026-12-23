// Work a key must not wait for (D83): the registry and the tray icon can block for as long as Windows, Explorer or a
// security product likes, and Windows drops a keyboard hook that answers late. One worker thread runs it, in order.
#pragma once
#include <functional>
namespace vikey { namespace later {
enum Job { LANGUAGE, SMART_SWITCH, TRAY, JOBS };
/// Queues the job; one of the same kind still waiting is replaced (only the last state counts).
void run(Job job, std::function<void()> work);
/// Waits until everything queued is done. False when that takes longer than ms.
bool finish(unsigned ms);
}}
