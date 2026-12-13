// Translate character keys before the host's missing CharacterTyped path.
// Rendering, caret, selection, navigation and editing remain native.
struct NoteBridgeScope { std::uint64_t epoch{},handle{};std::size_t page{}; };
struct NoteBridgeCharacter { NoteBridgeScope scope;std::uint32_t character{};unsigned repeat{1};bool paste{}; };
struct NoteBridgeModifiers { bool control{},alt{},windows{}; };
bool HandleNoteColorPickerMessage(MSG&,NoteBridgeModifiers) noexcept;
std::mutex NoteBridgeMutex;
std::array<NoteBridgeCharacter,MaximumNoteBytes+8> NoteBridgeQueue;
std::size_t NoteBridgeCount{};
NoteBridgeScope NoteBridgeCurrent{1,0,0};
D2RL::Widgets::ScreenRect NoteBridgeBounds{};
std::atomic_bool NoteBridgeFocused{},NoteBridgeArmed{},NoteBridgeVisible{},NoteBridgeStopping{};
std::atomic<HWND> NoteBridgeWindow{};
std::atomic<HHOOK> NoteBridgeHook{};
std::atomic_uint NoteBridgeCallbacks{};
bool NoteBridgeDraining{};
wchar_t NoteBridgeHighSurrogate{};
std::uint64_t NoteBridgeSurrogateEpoch{};

bool ValidateNoteCharacterInsertion() noexcept {
    constexpr std::uint8_t insert[]{0x48,0x8B,0xC4,0x44,0x88,0x40,0x18,0x55,0x57,0x48,0x8D,0xA8,0xE8,0xFE,0xFF,0xFF};
    constexpr std::uint8_t selection[]{0x89,0x87,0xA8,0x06,0,0,0x89,0x87,0xAC,0x06,0,0};
    return Context && Context->CheckExpectedBytes(0x887B30,insert,sizeof(insert))
        && Context->CheckExpectedBytes(0x88820C,selection,sizeof(selection));
}

void InvalidateNoteBridge() noexcept {
    NoteBridgeVisible.store(false,std::memory_order_release);
    NoteBridgeArmed.store(false,std::memory_order_release);
    NoteBridgeFocused.store(false,std::memory_order_release);
    std::lock_guard lock(NoteBridgeMutex);
    ++NoteBridgeCurrent.epoch;NoteBridgeCurrent.handle=0;NoteBridgeCurrent.page=0;NoteBridgeCount=0;
}
void DisarmNoteBridge() noexcept {
    // Keep already queued text for the UI listener to save before the click or
    // shortcut changes native focus. New character capture stops immediately.
    NoteBridgeArmed.store(false,std::memory_order_release);
    NoteBridgeFocused.store(false,std::memory_order_release);
}

bool QueueNoteBridgeCharacter(std::uint32_t character,unsigned repeat,bool paste=false) noexcept {
    if (!NoteBridgeFocused.load(std::memory_order_acquire)) return false;
    std::lock_guard lock(NoteBridgeMutex);
    if (!NoteBridgeFocused.load(std::memory_order_acquire) || NoteBridgeCount==NoteBridgeQueue.size()) return false;
    NoteBridgeQueue[NoteBridgeCount++]={NoteBridgeCurrent,character,(std::min)(repeat,256U),paste};
    return true;
}

bool IsNoteCharacterKey(WPARAM key,NoteBridgeModifiers modifiers) noexcept {
    if (modifiers.windows || (modifiers.alt && !modifiers.control)) return false;
    if (modifiers.control && !modifiers.alt) return key=='V';
    return (key>='A' && key<='Z') || (key>='0' && key<='9') || key==VK_SPACE
        || (key>=VK_NUMPAD0 && key<=VK_DIVIDE) || (key>=VK_OEM_1 && key<=VK_OEM_3)
        || (key>=VK_OEM_4 && key<=VK_OEM_8) || key==VK_OEM_102 || key==VK_PACKET;
}

auto (*TranslateNoteKey)(const MSG*) -> BOOL = TranslateMessage;

bool HandleNoteBridgeMessage(MSG& message,NoteBridgeModifiers modifiers) noexcept {
    if (message.hwnd!=NoteBridgeWindow.load(std::memory_order_acquire)) return false;
    if (HandleNoteColorPickerMessage(message,modifiers)) return true;
    if (message.message==WM_LBUTTONDOWN || message.message==WM_RBUTTONDOWN || message.message==WM_MBUTTONDOWN) {
        const auto x=static_cast<short>(LOWORD(message.lParam));
        const auto y=static_cast<short>(HIWORD(message.lParam));
        bool inside{};
        { std::lock_guard lock(NoteBridgeMutex);
          inside=NoteBridgeVisible.load() && x>=NoteBridgeBounds.x && y>=NoteBridgeBounds.y
              && x<NoteBridgeBounds.x+NoteBridgeBounds.width && y<NoteBridgeBounds.y+NoteBridgeBounds.height; }
        DisarmNoteBridge();
        if (inside && message.message==WM_LBUTTONDOWN) NoteBridgeArmed.store(true,std::memory_order_release);
        return false;
    }
    if (!NoteBridgeFocused.load(std::memory_order_acquire)) return false;
    if (message.message==WM_KEYDOWN || message.message==WM_SYSKEYDOWN) {
        const auto key=message.wParam;
        if (key==VK_ESCAPE) {
            CommitPending.store(true,std::memory_order_release);
            DisarmNoteBridge();message.message=WM_NULL;return true;
        }
        if ((key>=VK_F1 && key<=VK_F24) || key==VK_ESCAPE || key==VK_TAB || modifiers.windows
                || (modifiers.alt && !modifiers.control)
                || (modifiers.control && !modifiers.alt && key!='A' && key!='C' && key!='X' && key!='Z' && key!='V'
                    && key!=VK_CONTROL && key!=VK_LCONTROL && key!=VK_RCONTROL && key!=VK_SHIFT)) {
            DisarmNoteBridge();return false;
        }
        if (IsNoteCharacterKey(key,modifiers) && TranslateNoteKey(&message)) {
            // Translate once; replacing the key prevents the host pump from
            // translating it again or treating a note letter as a game action.
            message.message=WM_NULL;return true;
        }
    } else if (message.message==WM_CHAR || message.message==WM_SYSCHAR) {
        const auto character=static_cast<std::uint32_t>(message.wParam);
        if (character>=32 || character==0x16) {
            const unsigned repeat=(std::max)(1U,static_cast<unsigned>(LOWORD(message.lParam)));
            if (QueueNoteBridgeCharacter(character,repeat,character==0x16)) {
                message.message=WM_NULL;return true;
            }
        }
    } else if (message.message==WM_DEADCHAR || message.message==WM_SYSDEADCHAR) {
        // TranslateMessage retains composition state for the next key.
        message.message=WM_NULL;return true;
    }
    return false;
}

LRESULT CALLBACK NoteBridgeMessageHook(int code,WPARAM removed,LPARAM data) noexcept {
    ++NoteBridgeCallbacks;
    if (code==HC_ACTION && removed==PM_REMOVE && data && !NoteBridgeStopping.load(std::memory_order_acquire)) {
        auto& message=*reinterpret_cast<MSG*>(data);
        if (GetForegroundWindow()==NoteBridgeWindow.load(std::memory_order_acquire)) {
            const NoteBridgeModifiers modifiers{(GetKeyState(VK_CONTROL)&0x8000)!=0,
                (GetKeyState(VK_MENU)&0x8000)!=0,
                (GetKeyState(VK_LWIN)&0x8000)!=0 || (GetKeyState(VK_RWIN)&0x8000)!=0};
            (void)HandleNoteBridgeMessage(message,modifiers);
        } else DisarmNoteBridge();
    }
    const auto result=CallNextHookEx(NoteBridgeHook.load(),code,removed,data);
    --NoteBridgeCallbacks;return result;
}

struct NoteHostWindow { HWND window{};long long area{}; };
BOOL CALLBACK FindNoteHostWindow(HWND window,LPARAM parameter) noexcept {
    DWORD pid{};GetWindowThreadProcessId(window,&pid);
    if (pid!=GetCurrentProcessId() || !IsWindowVisible(window) || IsIconic(window)) return TRUE;
    RECT rect{};if (!GetClientRect(window,&rect)) return TRUE;
    const long long area=static_cast<long long>(rect.right-rect.left)*(rect.bottom-rect.top);
    auto& found=*reinterpret_cast<NoteHostWindow*>(parameter);
    if (area>=640LL*480 && area>found.area) found={window,area};
    return TRUE;
}
bool EnsureNoteBridge() noexcept {
    if (NoteBridgeStopping.load(std::memory_order_acquire)) return false;
    if (NoteBridgeHook.load() && IsWindow(NoteBridgeWindow.load())) return true;
    if (auto old=NoteBridgeHook.exchange(nullptr)) UnhookWindowsHookEx(old);
    NoteHostWindow found{};EnumWindows(FindNoteHostWindow,reinterpret_cast<LPARAM>(&found));
    if (!found.window || !IsWindowUnicode(found.window)) return false;
    const auto thread=GetWindowThreadProcessId(found.window,nullptr);
    const auto hook=SetWindowsHookExW(WH_GETMESSAGE,NoteBridgeMessageHook,nullptr,thread);
    if (!hook) return false;
    NoteBridgeWindow.store(found.window);NoteBridgeHook.store(hook);return true;
}
auto (*EnsureNoteBridgeHook)() noexcept -> bool = EnsureNoteBridge;

void RefreshNoteBridge() noexcept {
    using namespace D2RL::Widgets;
    if (!Context || !WidgetService || VisibleNoteStyle>=NoteStyles.size() || !PageNoteRenderEnabled.load()) {
        NoteBridgeVisible.store(false);InvalidateNoteBridge();return;
    }
    const auto& style=NoteStyles[VisibleNoteStyle];State state{};ScreenRect bounds{};
    if (WidgetService->getWidgetState(Context,style.handle,&state)!=Result::Success
            || WidgetService->getWidgetScreenRect(Context,style.handle,&bounds)!=Result::Success) {
        NoteBridgeVisible.store(false);InvalidateNoteBridge();return;
    }
    // Install while visible so the first click arms only this input's bounds.
    if (!EnsureNoteBridgeHook()) {
        static bool warned{};
        if (!warned) { warned=true;Context->LogWarn("SharedStashPageText: character input hook is unavailable; reopen the stash to retry."); }
        InvalidateNoteBridge();return;
    }
    NoteBridgeVisible.store(true);
    std::lock_guard lock(NoteBridgeMutex);NoteBridgeBounds=bounds;
    const bool focused=state.focused && state.visible && state.enabled && NoteBridgeArmed.load();
    if (!focused || NoteBridgeCurrent.page!=EditorPage || NoteBridgeCurrent.handle!=style.handle) {
        if (NoteBridgeFocused.exchange(false) || NoteBridgeCurrent.page!=EditorPage || NoteBridgeCurrent.handle!=style.handle) {
            ++NoteBridgeCurrent.epoch;NoteBridgeCount=0;
        }
        NoteBridgeCurrent.page=EditorPage;NoteBridgeCurrent.handle=style.handle;
    }
    NoteBridgeFocused.store(focused,std::memory_order_release);
}

bool NativeNoteSelectionBytes(std::size_t& selected) noexcept {
    __try {
        auto* manager=*reinterpret_cast<std::byte**>(Context->exeBase+NativePanelManagerRva);
        auto* panel=FindNoteNativeChild(manager,"shared-stash-page-text/Notes",256);
        if (!panel) return false;
        auto* input=FindNoteNativeChild(panel,NoteStyles[VisibleNoteStyle].name,MaximumPageCount+2);
        if (!input || ReadNoteNative<std::uintptr_t>(input,0)!=Context->exeBase+NativeInputVtableRva) return false;
        const auto a=ReadNoteNative<std::uint32_t>(input,0x6A8),b=ReadNoteNative<std::uint32_t>(input,0x6AC);
        const auto length=ReadNoteNative<std::size_t>(input,0x560);
        if (a>length || b>length || length>MaximumNoteBytes) return false;
        selected=a>b?a-b:b-a;return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool CallNativeNoteInsertion(const char* text) noexcept {
    __try {
        auto* manager=*reinterpret_cast<std::byte**>(Context->exeBase+NativePanelManagerRva);
        auto* panel=FindNoteNativeChild(manager,"shared-stash-page-text/Notes",256);
        if (!panel) return false;
        auto* input=FindNoteNativeChild(panel,NoteStyles[VisibleNoteStyle].name,MaximumPageCount+2);
        if (!input || ReadNoteNative<std::uintptr_t>(input,0)!=Context->exeBase+NativeInputVtableRva) return false;
        using Insert=void(__fastcall*)(std::byte*,const char*,bool);
        reinterpret_cast<Insert>(Context->exeBase+0x887B30)(input,text,true);return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
auto (*InsertNoteCharacters)(const char*) noexcept -> bool = CallNativeNoteInsertion;
auto (*ReadNoteSelection)(std::size_t&) noexcept -> bool = NativeNoteSelectionBytes;

bool ReadNoteClipboard(std::wstring& text) {
    if (!OpenClipboard(NoteBridgeWindow.load())) return false;
    const auto data=GetClipboardData(CF_UNICODETEXT);
    const auto bytes=data?GlobalSize(data):0;
    const auto* value=data?static_cast<const wchar_t*>(GlobalLock(data)):nullptr;
    if (value) {
        const auto maximum=(std::min)(bytes/sizeof(wchar_t),static_cast<SIZE_T>(MaximumNoteBytes+1));
        std::size_t length{};while (length<maximum && value[length]) ++length;
        text.assign(value,length);GlobalUnlock(data);
    }
    CloseClipboard();return value!=nullptr;
}
auto (*ReadNotePaste)(std::wstring&) -> bool = ReadNoteClipboard;

std::string NoteBridgeUtf8(std::wstring_view wide) {
    if (wide.empty()) return {};
    const int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.data(),static_cast<int>(wide.size()),nullptr,0,nullptr,nullptr);
    if (size<=0) return {};
    std::string text(static_cast<std::size_t>(size),'\0');
    if (WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.data(),static_cast<int>(wide.size()),text.data(),size,nullptr,nullptr)!=size) return {};
    return text;
}

void DrainNoteBridge() noexcept {
    if (NoteBridgeDraining || !Active.load() || !Context || !WidgetService) return;
    { std::lock_guard lock(NoteBridgeMutex);if (!NoteBridgeCount) return; }
    std::array<NoteBridgeCharacter,MaximumNoteBytes+8> pending{};std::size_t count{};NoteBridgeScope scope{};
    { std::lock_guard lock(NoteBridgeMutex);count=NoteBridgeCount;if (!count) return;
      std::copy_n(NoteBridgeQueue.begin(),count,pending.begin());NoteBridgeCount=0;scope=NoteBridgeCurrent; }
    if (VisibleNoteStyle>=NoteStyles.size() || EditorPage!=scope.page
            || NoteStyles[VisibleNoteStyle].handle!=scope.handle) return;
    D2RL::Widgets::State state{};
    if (WidgetService->getWidgetState(Context,scope.handle,&state)!=D2RL::Widgets::Result::Success || !state.focused) return;
    NoteBridgeDraining=true;
    try {
        for (std::size_t i=0;i<count;++i) {
            const auto& entry=pending[i];
            { std::lock_guard lock(NoteBridgeMutex);if (entry.scope.epoch!=NoteBridgeCurrent.epoch) continue; }
            if (entry.scope.page!=scope.page || entry.scope.handle!=scope.handle) continue;
            if (NoteBridgeSurrogateEpoch!=entry.scope.epoch) { NoteBridgeHighSurrogate=0;NoteBridgeSurrogateEpoch=entry.scope.epoch; }
            std::wstring wide;
            if (entry.paste) {
                NoteBridgeHighSurrogate=0;
                if (!ReadNotePaste(wide)) { Context->LogWarn("SharedStashPageText: clipboard is unavailable; paste can be retried.");continue; }
                for (auto& ch : wide) if (ch==L'\r' || ch==L'\n' || ch==L'\t') ch=L' ';
            } else {
                const auto ch=static_cast<wchar_t>(entry.character);
                if (ch>=0xD800 && ch<=0xDBFF) { NoteBridgeHighSurrogate=ch;continue; }
                if (ch>=0xDC00 && ch<=0xDFFF) {
                    if (!NoteBridgeHighSurrogate) continue;
                    wide.push_back(NoteBridgeHighSurrogate);NoteBridgeHighSurrogate=0;
                } else NoteBridgeHighSurrogate=0;
                wide.push_back(ch);
            }
            const auto converted=NoteBridgeUtf8(wide);
            for (unsigned repeat=0;repeat<entry.repeat && !converted.empty();++repeat) {
                if (!SavePageInput()) break;
                std::size_t selected{};if (!ReadNoteSelection(selected) || selected>LastNativeNoteText.size()) break;
                const auto available=MaximumNoteBytes-(LastNativeNoteText.size()-selected);
                auto input=LimitNoteUtf8(converted);
                if (input.size()>available) {
                    auto end=available;
                    while (end && (static_cast<unsigned char>(input[end])&0xC0)==0x80) --end;
                    input=input.substr(0,end);
                }
                if (input.empty()) break;
                const std::string owned(input);
                if (!InsertNoteCharacters(owned.c_str()) || !SavePageInput()) break;
            }
        }
    } catch (...) { Context->LogWarn("SharedStashPageText: character input failed; note data was retained."); }
    NoteBridgeDraining=false;
}

void StopNoteBridge() noexcept {
    NoteBridgeStopping.store(true);NoteBridgeVisible.store(false);InvalidateNoteBridge();
    if (auto hook=NoteBridgeHook.exchange(nullptr)) UnhookWindowsHookEx(hook);
    const auto until=GetTickCount64()+250;
    while (NoteBridgeCallbacks.load() && GetTickCount64()<until) Sleep(1);
    NoteBridgeWindow.store(nullptr);
}
