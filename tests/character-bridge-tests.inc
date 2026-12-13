std::size_t MockSelectionStart{},MockSelectionEnd{};
unsigned Translations{},CharacterInsertions{};
void CheckNoteCharacterBridge() {
    const auto host=reinterpret_cast<HWND>(1);
    NoteBridgeWindow.store(host);NativeFocused=true;
    TranslateNoteKey=[](const MSG*)->BOOL { ++Translations;return TRUE; };
    ReadNoteSelection=[](std::size_t& selected) noexcept { selected=MockSelectionEnd-MockSelectionStart;return true; };
    InsertNoteCharacters=[](const char* text) noexcept {
        auto& current=Inputs[VisibleNoteStyle];
        if (MockSelectionEnd>current.size()) return false;
        current.replace(MockSelectionStart,MockSelectionEnd-MockSelectionStart,text);
        MockSelectionStart+=std::strlen(text);MockSelectionEnd=MockSelectionStart;
        ++CharacterInsertions;Message("Edit");return true;
    };
    ReadNotePaste=[](std::wstring& text) { text=L"Rune\npage";return true; };
    RefreshNoteBridge();
    Check(!NoteBridgeFocused.load(),"native focus alone captured typing without a note click");
    auto click=[&] {
        RefreshNoteBridge();
        MSG message{};message.hwnd=host;message.message=WM_LBUTTONDOWN;message.lParam=MAKELPARAM(120,60);
        Check(!HandleNoteBridgeMessage(message,{}),"note click was consumed instead of reaching native focus handling");
        RefreshNoteBridge();
        Check(NoteBridgeFocused.load(),"new note click did not restore its armed native input scope");
    };
    click();Check(NoteBridgeFocused.load(),"click inside the native note did not arm character input");
    MockSelectionStart=MockSelectionEnd=5;
    MSG key{};key.hwnd=host;key.message=WM_KEYDOWN;key.wParam='X';
    Check(HandleNoteBridgeMessage(key,{}) && key.message==WM_NULL && Translations==1,
        "character key was not translated exactly once before host handling");
    MSG character{};character.hwnd=host;character.message=WM_CHAR;character.wParam='X';character.lParam=1;
    Check(HandleNoteBridgeMessage(character,{}) && character.message==WM_NULL && Inputs[0]=="Runes",
        "character message was duplicated or changed native input on the message thread");
    DrainNoteBridge();
    Check(Inputs[0]=="RunesX" && Pages[0].text=="RunesX" && CharacterInsertions==1,
        "queued character did not reach native insertion, edit notification and persistence");
    MockSelectionStart=MockSelectionEnd=2;
    QueueNoteBridgeCharacter('Y',1);DrainNoteBridge();
    Check(Inputs[0]=="RuYnesX" && MockSelectionStart==3,"character insertion did not respect the native middle caret");
    MockSelectionStart=2;MockSelectionEnd=4;
    QueueNoteBridgeCharacter('Z',1);DrainNoteBridge();
    Check(Inputs[0]=="RuZesX","character insertion did not replace native selection");
    MSG navigation{};navigation.hwnd=host;navigation.message=WM_KEYDOWN;navigation.wParam=VK_BACK;
    const auto translated=Translations;
    Check(!HandleNoteBridgeMessage(navigation,{}) && navigation.message==WM_KEYDOWN && Translations==translated,
        "Backspace was swallowed or translated by the character bridge");
    navigation.wParam=VK_HOME;
    Check(!HandleNoteBridgeMessage(navigation,{}) && navigation.message==WM_KEYDOWN,"native Home/caret navigation was intercepted");
    navigation.wParam='A';Check(!HandleNoteBridgeMessage(navigation,{true,false,false}),"native Ctrl+A selection was intercepted");
    MSG escape=navigation;escape.wParam=VK_ESCAPE;CommitPending.store(false);
    Check(HandleNoteBridgeMessage(escape,{}) && escape.message==WM_NULL && CommitPending.load() && !NoteBridgeArmed.load(),
        "Escape did not use the same commit/defocus request as Enter or leaked to the game menu");
    CommitPending.store(false);click();
    navigation.wParam=VK_OEM_3;
    Check(!HandleNoteBridgeMessage(navigation,{true,false,false}) && !NoteBridgeArmed.load(),
        "loader console shortcut retained note character capture");
    RefreshNoteBridge();Check(!NoteBridgeFocused.load(),"notes recaptured console input without another note click");
    click();MockSelectionStart=MockSelectionEnd=0;
    QueueNoteBridgeCharacter(0x16,1,true);DrainNoteBridge();
    Check(Inputs[0].starts_with("Rune page"),"explicit paste did not use Unicode clipboard data as a single note line");
    const auto before=Inputs[0];
    QueueNoteBridgeCharacter('Q',1);InvalidateNoteBridge();DrainNoteBridge();
    Check(Inputs[0]==before,"queued text survived loss of note focus");
    click();QueueNoteBridgeCharacter('Q',1);EditorPage=2;DrainNoteBridge();EditorPage=1;
    Check(Inputs[0]==before,"queued text was applied after an editor-page transition");
    click();MockSelectionStart=MockSelectionEnd=Inputs[0].size();
    QueueNoteBridgeCharacter(0xD83D,1);DrainNoteBridge();
    Check(Inputs[0]==before,"unpaired high surrogate was inserted into UTF-8 notes");
    QueueNoteBridgeCharacter(0xDE00,1);DrainNoteBridge();
    Check(Inputs[0].ends_with("\xF0\x9F\x98\x80"),"UTF-16 surrogate pair was not inserted as one complete UTF-8 character");
    Inputs[0]=std::string(255,'A');Message("Edit");MockSelectionStart=MockSelectionEnd=255;
    QueueNoteBridgeCharacter(0xE9,1);DrainNoteBridge();
    Check(Inputs[0].size()==255,"byte limit allowed a split UTF-8 character");
    MockSelectionStart=0;MockSelectionEnd=255;QueueNoteBridgeCharacter(0xE9,1);DrainNoteBridge();
    Check(Inputs[0]=="\xC3\xA9","full-length selection replacement lost its byte budget");
    MockSelectionStart=MockSelectionEnd=Inputs[0].size();QueueNoteBridgeCharacter('Q',1);
    MSG outside{};outside.hwnd=host;outside.message=WM_LBUTTONDOWN;outside.lParam=MAKELPARAM(400,200);
    HandleNoteBridgeMessage(outside,{});DrainNoteBridge();RefreshNoteBridge();
    Check(Inputs[0]=="\xC3\xA9Q" && Pages[0].text==Inputs[0],"clicking away discarded text queued before native focus changed");
    Check(!NoteBridgeFocused.load() && !NoteBridgeArmed.load(),"clicking another control retained note capture");
    click();const auto lossOfFocus=Inputs[0];QueueNoteBridgeCharacter('Q',1);NativeFocused=false;DrainNoteBridge();
    Check(Inputs[0]==lossOfFocus,"text was inserted after native focus moved to another control");NativeFocused=true;
    click();MSG system{};system.hwnd=host;system.message=WM_KEYDOWN;system.wParam=VK_F1;
    Check(!HandleNoteBridgeMessage(system,{}) && system.message==WM_KEYDOWN && !NoteBridgeArmed.load(),
        "function-key shortcut was swallowed or retained note capture");
    click();system.wParam='L';
    Check(!HandleNoteBridgeMessage(system,{false,false,true}) && system.message==WM_KEYDOWN && !NoteBridgeArmed.load(),
        "Windows shortcut was intercepted by note input");
    MSG foreign=character;foreign.hwnd=reinterpret_cast<HWND>(2);foreign.message=WM_CHAR;
    Check(!HandleNoteBridgeMessage(foreign,{}) && foreign.message==WM_CHAR,"foreign window character input was consumed");
    click();MSG dead{};dead.hwnd=host;dead.message=WM_DEADCHAR;dead.wParam=L'\xB4';
    const auto queued=NoteBridgeCount;
    Check(HandleNoteBridgeMessage(dead,{}) && NoteBridgeCount==queued,"dead-key accent was inserted before composition");
    Inputs[0]="Runes";Message("Edit");MockSelectionStart=MockSelectionEnd=5;
    NativeFocused=false;InvalidateNoteBridge();
}
