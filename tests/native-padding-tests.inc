void CheckNativePaddingOwnership() {
    std::array<std::byte,0x100> manager{},panel{};
    std::array<std::byte,0x14C8> input{},other{};
    std::array<std::byte*,1> roots{panel.data()};
    std::array<std::byte*,2> children{other.data(),input.data()};
    const auto put=[]<class T,std::size_t N>(std::array<std::byte,N>& object,std::size_t offset,const T& value) {
        std::memcpy(object.data()+offset,&value,sizeof(value));
    };
    const auto setName=[&]<std::size_t N>(std::array<std::byte,N>& object,const char* name) {
        put(object,8,name);put(object,0x10,std::strlen(name));
    };
    setName(manager,"PanelManager");setName(panel,"shared-stash-page-text/Notes");
    setName(input,"NoteText0");setName(other,"ForeignInput");
    put(manager,0x58,roots.data());put(manager,0x60,roots.size());
    put(panel,0x30,manager.data());put(panel,0x58,children.data());put(panel,0x60,children.size());
    panel[0x50]=panel[0x51]=std::byte{1};
    put(input,0x30,panel.data());put(input,0,std::uintptr_t{NativeInputVtableRva});
    const auto bounds=NativeNoteLayoutRect();
    put(input,0x70,D2RL::Widgets::Rect{0,0,bounds.width,bounds.height});
    put(input,0x780,std::uint32_t{256});input[0x69C]=std::byte{1};
    put(input,NativePaddingOffset,std::array<std::int32_t,4>{12,12,12,12});
    put(input,NativeHdPaddingOffset,std::array<std::int32_t,4>{12,12,12,12});
    put(input,NativeSdPaddingOffset,std::array<std::int32_t,4>{3,3,3,3});
    const auto before=input,foreign=other;
    Check(RepairOwnNativeNotePadding(manager.data(),0,"NoteText0"),"validated plugin input padding was not repaired");
    bool onlyPadding=true;
    for (std::size_t i=0;i<input.size();++i) {
        const bool margin=(i>=NativePaddingOffset && i<NativePaddingOffset+16)
            || (i>=NativeHdPaddingOffset && i<NativeHdPaddingOffset+16)
            || (i>=NativeSdPaddingOffset && i<NativeSdPaddingOffset+16);
        if (input[i]!=(margin?std::byte{}:before[i])) onlyPadding=false;
    }
    Check(onlyPadding && other==foreign,"native padding repair touched another field or widget");
    Check(RepairOwnNativeNotePadding(manager.data(),0,"NoteText0"),"padding repair was not idempotent on reopen");
    const auto reject=[&](const char* reason) {
        const auto snapshot=input;
        Check(!RepairOwnNativeNotePadding(manager.data(),0,"NoteText0") && input==snapshot,reason);
    };
    input=before;put(input,0,std::uintptr_t{NativeInputVtableRva+8});reject("unexpected input vtable was mutated");
    input=before;put(input,0x30,manager.data());reject("input with a foreign parent was mutated");
    input=before;put(panel,0x30,input.data());reject("foreign root ownership was accepted");put(panel,0x30,manager.data());
    input=before;put(input,NativeHdPaddingOffset,std::array<std::int32_t,4>{13,12,12,12});reject("unknown padding layout was mutated");
    input=before;put(input,0x70,D2RL::Widgets::Rect{0,0,bounds.width+1,bounds.height});reject("unexpected mod input bounds were mutated");
    input=before;input[0x69C]=std::byte{};reject("noncentered custom input was mutated");
    input=before;put(input,0x780,std::uint32_t{512});reject("unexpected input character limit was mutated");
    input=before;panel[0x51]=std::byte{};reject("closed native panel was mutated");panel[0x51]=std::byte{1};
    input=before;put(manager,0x60,std::size_t{257});reject("unbounded native root list was traversed");put(manager,0x60,roots.size());
    input=before;children[0]=input.data();reject("ambiguous duplicate input names were accepted");children[0]=other.data();
    input=before;setName(panel,"another-plugin/Notes");reject("another plugin's panel was mutated");
}
