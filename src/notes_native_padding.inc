// InputTextBoxWidget resets its effective padding from separate HD/SD caches
// after parsing layout JSON. The SDK has no padding setter. Touch only this
// plugin's named native inputs, on the UI thread, after validating the layout.
constexpr std::uintptr_t NativePanelManagerRva = 0x3440170;
constexpr std::uintptr_t NativeInputVtableRva = 0x1D77A60;
constexpr std::size_t NativePaddingOffset = 0x73C;
constexpr std::size_t NativeHdPaddingOffset = 0x75C;
constexpr std::size_t NativeSdPaddingOffset = 0x770;

bool ValidateNativeInputPadding() noexcept {
    constexpr std::uint8_t managerLoad[]{0x48,0x8B,0x0D,0xC6,0x9F,0xBF,0x02};
    constexpr std::uint8_t treeFields[]{0x48,0x89,0x73,0x58,0x48,0x89,0x73,0x60,
        0x48,0x89,0x73,0x68,0x48,0x89,0x73,0x70,0x48,0x89,0x73,0x78};
    constexpr std::uint8_t parentField[]{0x48,0x89,0x7B,0x30};
    constexpr std::uint8_t inputVtable[]{0x48,0x8D,0x05,0xB1,0x0D,0x4F,0x01};
    constexpr std::uint8_t paddingFields[]{
        0xC7,0x87,0x3C,0x07,0,0,3,0,0,0,0xC7,0x87,0x40,0x07,0,0,3,0,0,0,
        0xC7,0x87,0x44,0x07,0,0,3,0,0,0,0xC7,0x87,0x48,0x07,0,0,3,0,0,0,
        0xC7,0x87,0x5C,0x07,0,0,12,0,0,0,0xC7,0x87,0x60,0x07,0,0,12,0,0,0,
        0xC7,0x87,0x64,0x07,0,0,12,0,0,0,0xC7,0x87,0x68,0x07,0,0,12,0,0,0,
        0xC7,0x87,0x70,0x07,0,0,3,0,0,0,0xC7,0x87,0x74,0x07,0,0,3,0,0,0,
        0xC7,0x87,0x78,0x07,0,0,3,0,0,0,0xC7,0x87,0x7C,0x07,0,0,3,0,0,0};
    constexpr std::uint8_t paddingReset[]{0xB9,0x70,0x07,0,0,0xBA,0x5C,0x07,0,0,
        0x0F,0x45,0xCA,0x80,0xBB,0x88,0x05,0,0,0,0x0F,0x10,0x04,0x19,
        0x0F,0x11,0x83,0x3C,0x07,0,0};
    return Context && Context->CheckExpectedBytes(0x8461A3,managerLoad,sizeof(managerLoad))
        && Context->CheckExpectedBytes(0x854767,treeFields,sizeof(treeFields))
        && Context->CheckExpectedBytes(0x854780,parentField,sizeof(parentField))
        && Context->CheckExpectedBytes(0x886CA8,inputVtable,sizeof(inputVtable))
        && Context->CheckExpectedBytes(0x886F2C,paddingFields,sizeof(paddingFields))
        && Context->CheckExpectedBytes(0x88B0F1,paddingReset,sizeof(paddingReset));
}

template<class T> T ReadNoteNative(const std::byte* object,std::size_t offset) noexcept {
    T value{};
    std::memcpy(&value,object+offset,sizeof(value));
    return value;
}

bool NoteNativeNameEquals(const std::byte* object,std::string_view expected) noexcept {
    if (!object || expected.empty() || expected.size()>127
            || ReadNoteNative<std::size_t>(object,0x10)!=expected.size()) return false;
    const auto text=ReadNoteNative<const char*>(object,8);
    return text && std::memcmp(text,expected.data(),expected.size())==0;
}

std::byte* FindNoteNativeChild(std::byte* parent,std::string_view expected,std::size_t limit) noexcept {
    const auto count=ReadNoteNative<std::size_t>(parent,0x60);
    const auto children=ReadNoteNative<std::byte**>(parent,0x58);
    if (count>limit || (count && !children)) return nullptr;
    std::byte* found{};
    for (std::size_t i=0;i<count;++i) {
        auto* child=children[i];
        if (NoteNativeNameEquals(child,expected)) {
            if (found || ReadNoteNative<std::byte*>(child,0x30)!=parent) return nullptr;
            found=child;
        }
    }
    return found;
}

bool RepairOwnNativeNotePadding(std::byte* manager,std::uintptr_t exeBase,std::string_view name) noexcept {
    __try {
        if (!NoteNativeNameEquals(manager,"PanelManager")) return false;
        auto* panel=FindNoteNativeChild(manager,"shared-stash-page-text/Notes",256);
        if (!panel || panel[0x50]==std::byte{} || panel[0x51]==std::byte{}) return false;
        auto* input=FindNoteNativeChild(panel,name,MaximumPageCount+2);
        if (!input || ReadNoteNative<std::uintptr_t>(input,0)!=exeBase+NativeInputVtableRva) return false;
        // Validate the plugin layout too: an unexpected mod override stays untouched.
        const auto rect=ReadNoteNative<D2RL::Widgets::Rect>(input,0x70);
        const auto expected=NativeNoteLayoutRect();
        int fittedHeight=expected.height;
        for (const auto& style : NoteStyles)
            if (style.name==name && style.appliedHeight) fittedHeight=style.appliedHeight;
        if (rect.x || rect.y || rect.width!=expected.width
                || (rect.height!=expected.height && rect.height!=fittedHeight)
                || ReadNoteNative<std::uint32_t>(input,0x780)!=MaximumNoteBytes
                || input[0x784]!=std::byte{} || input[0x69C]!=std::byte{1}) return false;
        const auto current=ReadNoteNative<std::array<std::int32_t,4>>(input,NativePaddingOffset);
        const auto hd=ReadNoteNative<std::array<std::int32_t,4>>(input,NativeHdPaddingOffset);
        const auto sd=ReadNoteNative<std::array<std::int32_t,4>>(input,NativeSdPaddingOffset);
        constexpr std::array<std::int32_t,4> zero{},hdDefault{12,12,12,12},sdDefault{3,3,3,3};
        if ((current!=zero && current!=hdDefault && current!=sdDefault)
                || (hd!=zero && hd!=hdDefault) || (sd!=zero && sd!=sdDefault)) return false;
        std::memcpy(input+NativePaddingOffset,zero.data(),sizeof(zero));
        std::memcpy(input+NativeHdPaddingOffset,zero.data(),sizeof(zero));
        std::memcpy(input+NativeSdPaddingOffset,zero.data(),sizeof(zero));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool PrepareNativeNoteInput(const char* name) noexcept {
    __try {
        if (!Context || !Context->exeBase || !name) return false;
        auto* manager=*reinterpret_cast<std::byte**>(Context->exeBase+NativePanelManagerRva);
        return RepairOwnNativeNotePadding(manager,Context->exeBase,name);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

auto (*PrepareNoteInput)(const char*) noexcept -> bool = PrepareNativeNoteInput;
