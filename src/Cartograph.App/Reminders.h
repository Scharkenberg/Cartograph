// Notifications for a connection: when to leave, where to change and where to get off.
// Windows shows them at their times, also when the app is closed. Nothing runs until then.
#pragma once
#include <winrt/Cartograph.Maps.h>

bool Remind(winrt::Cartograph::Maps::Connection const& trip); // instead of those before; false: Windows doesn't show any
void ForgetReminders();
