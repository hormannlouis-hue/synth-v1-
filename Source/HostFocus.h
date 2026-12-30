#pragma once
// After a value has been typed, the keyboard belongs to the host again (space = play). Windows only; elsewhere nothing happens.
namespace wts
{
void* keyboardFocusNow() noexcept;                 // call before the entry takes the keyboard
void giveKeyboardFocusBack (void* to) noexcept;    // to: what keyboardFocusNow() returned; `to` gone or null: nothing
}
