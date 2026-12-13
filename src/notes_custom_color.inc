bool ValidateNativeNoteColor() noexcept {
    constexpr std::uint8_t selectColor[]{0xB8,0x0C,0x07,0,0,0x48,0x8B,0x74,0x24,0x58,
        0xB9,0xFC,0x06,0,0,0x48,0x8B,0x5C,0x24,0x50,0x0F,0x44,0xC1,
        0x80,0xBF,0x20,0x0C,0,0,0,0x0F,0x10,0x04,0x38,0x0F,0x11,0x87,0x60,0x06,0,0};
    return Context && Context->CheckExpectedBytes(0x88EA31,selectColor,sizeof(selectColor));
}
bool WriteOwnedNoteColor(std::byte* manager,std::uintptr_t base,std::string_view name,
        const std::array<std::uint8_t,3>& color) noexcept {
    __try {
        if (!NoteNativeNameEquals(manager,"PanelManager")) return false;
        auto* panel=FindNoteNativeChild(manager,"shared-stash-page-text/Notes",256);
        if (!panel) return false;
        auto* input=FindNoteNativeChild(panel,name,MaximumPageCount+2);
        if (!input || ReadNoteNative<std::uintptr_t>(input,0)!=base+NativeInputVtableRva) return false;
        const auto current=ReadNoteNative<std::array<std::uint32_t,4>>(input,0x660);
        const auto normal=ReadNoteNative<std::array<std::uint32_t,4>>(input,0x70C);
        for (auto channel : current) if (channel>255) return false;
        for (auto channel : normal) if (channel>255) return false;
        const std::array<std::uint32_t,4> rgba{color[0],color[1],color[2],255};
        std::memcpy(input+0x660,rgba.data(),sizeof(rgba));
        std::memcpy(input+0x70C,rgba.data(),sizeof(rgba));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool SetNativeNoteInputColor(const char* name,const std::array<std::uint8_t,3>& color) noexcept {
    __try {
        if (!Context || !Context->exeBase || !name) return false;
        auto* manager=*reinterpret_cast<std::byte**>(Context->exeBase+NativePanelManagerRva);
        return WriteOwnedNoteColor(manager,Context->exeBase,name,color);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
auto (*SetNoteInputColor)(const char*,const std::array<std::uint8_t,3>&) noexcept -> bool = SetNativeNoteInputColor;
