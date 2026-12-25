/*
 *  winkey.h - the Windows key for the Mac only, no Start menu: two pieces of ShapeShiftShaver's
 *  SheepShaver/src/Windows/main_windows.cpp (8dc5e0ea), as they are. ShapeShiftShaver is their home: corrections go there.
 *
 *  ShapeShiftShaver (C) 2026 Alexandre Lollini (alollini) and contributors; SheepShaver (C) 1997-2008 Christian Bauer and
 *  Marc Hellwig. GNU GPL, version 2 or later.
 */
static HHOOK keyboard_hook;
static LRESULT CALLBACK low_level_keyboard_hook(int nCode, WPARAM wParam, LPARAM lParam);

// The Windows key's hook and the message loop it runs in (SSS 0.1.60)
extern volatile bool winkey_hooked, winkey_down[2];	// video_sdl2.cpp (0.1.66)
static DWORD WINAPI winkey_thread(LPVOID)
{
	keyboard_hook = SetWindowsHookEx(WH_KEYBOARD_LL, low_level_keyboard_hook, GetModuleHandle(NULL), 0);
	winkey_hooked = keyboard_hook != NULL;
	MSG msg;
	while (keyboard_hook && GetMessage(&msg, NULL, 0, 0) > 0)
		;
	return 0;
}

/*
 *  Low level keyboard hook allowing us to intercept events involving the Windows key
 */
static LRESULT CALLBACK low_level_keyboard_hook(int nCode, WPARAM wParam, LPARAM lParam)
{
	// Not a relevant event, immediately pass it on
	if (nCode != HC_ACTION)
        return CallNextHookEx(keyboard_hook, nCode, wParam, lParam);

	KBDLLHOOKSTRUCT *p = (KBDLLHOOKSTRUCT *)lParam;
	switch (wParam) {
		case WM_KEYDOWN:
		case WM_KEYUP:
		case WM_SYSKEYDOWN:		// (the Windows key while Alt is held: 0.1.66)
		case WM_SYSKEYUP:
			// Intercept left/right windows keys when we have keyboard focus so Windows doesn't handle them.
			// SSS 0.1.66: a press goes whole to us or whole to Windows, decided at its
			// first down: its up follows it whatever has the focus then (before, a
			// key-down taken here and a key-up left to Windows, or the reverse, left
			// Mac OS or Windows itself with the key down: Command stuck, and "held"
			// at the next start). The hook also keeps the keys' real state.
			if (p->vkCode == VK_LWIN || p->vkCode == VK_RWIN) {
				const int k = p->vkCode == VK_RWIN;
				const bool down = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
				static bool ours[2];
				if (down && !winkey_down[k]) {			// a new press (not a repeat)
					bool focus = false;
#ifdef USE_SDL_VIDEO
					focus = sdl_window && (SDL_GetWindowFlags(sdl_window) & SDL_WINDOW_INPUT_FOCUS);
#endif
					ours[k] = focus;
				}
				winkey_down[k] = down;
				const bool intercept_event = ours[k];
				if (!down)
					ours[k] = false;

				// If we've determined we should intercept the event, intercept it. But pass the event onto SDL so SheepShaver handles it.
				if (intercept_event) {
					SDL_Event e;
					memset(&e, 0, sizeof(e));
					e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
#if SDL_VERSION_ATLEAST(3, 0, 0)
					e.key.key = (p->vkCode == VK_LWIN) ? SDLK_LGUI : SDLK_RGUI;
					e.key.scancode = (p->vkCode == VK_LWIN) ? SDL_SCANCODE_LGUI : SDL_SCANCODE_RGUI;
#else
					e.key.keysym.sym = (p->vkCode == VK_LWIN) ? SDLK_LGUI : SDLK_RGUI;
					e.key.keysym.scancode = (p->vkCode == VK_LWIN) ? SDL_SCANCODE_LGUI : SDL_SCANCODE_RGUI;
#endif
					SDL_PushEvent(&e);
					return 1;
				}
			}
			break;
	}

	// If we fall here, we weren't supposed to intercept it.
	return CallNextHookEx(keyboard_hook, nCode, wParam, lParam);
}
