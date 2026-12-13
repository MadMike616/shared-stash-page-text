struct NativeNoteLine {
    float scale{};
    std::int32_t pixels{};
};

bool ValidateNativeNoteMeasurement() noexcept {
    constexpr std::uint8_t measure[]{0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xEC,0x50};
    constexpr std::uint8_t scaleFields[]{0x48,0x8B,0x49,0x30,0x48,0x85,0xC9,0x74,0x13,
        0xE8,0xE9,0xFF,0xFF,0xFF,0xF3,0x0F,0x59,0x83,0x80,0,0,0};
    constexpr std::uint8_t selectFont[]{0x48,0x89,0x5C,0x24,0x10,0x48,0x89,0x7C,0x24,0x18};
    constexpr std::uint8_t fontField[]{0x8B,0x89,0xF8,0x06,0,0};
    return Context && Context->CheckExpectedBytes(0x903CD0,measure,sizeof(measure))
        && Context->CheckExpectedBytes(0x1E6759,scaleFields,sizeof(scaleFields))
        && Context->CheckExpectedBytes(0x903050,selectFont,sizeof(selectFont))
        && Context->CheckExpectedBytes(0x887B4E,fontField,sizeof(fontField));
}

bool MeasureNativeNoteLine(const char* name,NativeNoteLine& line) noexcept {
    __try {
        auto* manager=*reinterpret_cast<std::byte**>(Context->exeBase+NativePanelManagerRva);
        if (!NoteNativeNameEquals(manager,"PanelManager")) return false;
        auto* panel=FindNoteNativeChild(manager,"shared-stash-page-text/Notes",256);
        if (!panel) return false;
        auto* input=FindNoteNativeChild(panel,name,MaximumPageCount+2);
        if (!input || ReadNoteNative<std::uintptr_t>(input,0)!=Context->exeBase+NativeInputVtableRva) return false;
        float scale=1.0F;
        auto* ancestor=input;
        for (std::size_t depth=0;ancestor && depth<32;++depth) {
            const auto part=ReadNoteNative<float>(ancestor,0x80);
            if (!std::isfinite(part) || part<=0 || part>16) return false;
            scale*=part;
            ancestor=ReadNoteNative<std::byte*>(ancestor,0x30);
        }
        if (ancestor || !std::isfinite(scale) || scale<0.01F || scale>16) return false;
        const auto rect=ReadNoteNative<D2RL::Widgets::Rect>(input,0x70);
        const std::int32_t bounds[]{static_cast<int>(rect.width*scale),static_cast<int>(rect.height*scale)};
        using Measure=std::uint64_t(__fastcall*)(const char*,const void*,float,const std::int32_t*);
        using SelectFont=int(__fastcall*)(int);
        const auto select=reinterpret_cast<SelectFont>(Context->exeBase+0x903050);
        const auto previous=select(ReadNoteNative<int>(input,0x6F8));
        std::uint64_t size{};
        // Match native insertion's font selection and restore it even on a fault.
        __try { size=reinterpret_cast<Measure>(Context->exeBase+0x903CD0)("X",input+0x658,scale,bounds); }
        __finally { select(previous); }
        line={scale,static_cast<std::int32_t>(size>>32)};
        return line.pixels>0 && line.pixels<=4096;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool FittedNoteRects(const NativeNoteLine& line,D2RL::Widgets::Rect& root,D2RL::Widgets::Rect& child) noexcept {
    if (!std::isfinite(line.scale) || line.scale<0.01F || line.scale>16 || line.pixels<=0 || line.pixels>4096) return false;
    root=NativeNoteLayoutRect();
    // The native insertion test compares integer pixel heights. Reserve one
    // physical pixel beyond the measured line, then round the native height up.
    const double minimum=std::ceil((static_cast<double>(line.pixels)+1.0)/line.scale);
    if (minimum>NativeLayoutHeight) return false;
    int height=(std::max)(root.height,static_cast<int>(minimum));
    // Grow equally above and below the configured center, including when the
    // minimum requires an odd number of native units. Stored geometry stays intact.
    if ((height-root.height)%2) ++height;
    root.y-=(height-root.height)/2;
    root.height=height;
    child={0,0,root.width,height};
    return true;
}

auto (*ReadNoteLine)(const char*,NativeNoteLine&) noexcept -> bool = MeasureNativeNoteLine;

bool FitNativeNoteInput(NativeNoteStyle& style) noexcept {
    using namespace D2RL::Widgets;
    NativeNoteLine line{};Rect root{},child{};
    if (!ReadNoteLine(style.name.c_str(),line) || !FittedNoteRects(line,root,child)) return false;
    if (WidgetService->setWidgetRect(Context,NoteRoot,&root)!=Result::Success) return false;
    WidgetHandle background{};
    if (WidgetService->findWidget(Context,NoteRoot,"NoteBackground",&background)!=Result::Success) return false;
    const auto resized=WidgetService->setWidgetRect(Context,background,&child);
    const auto released=WidgetService->releaseHandle(Context,background);
    if (resized!=Result::Success || released!=Result::Success) return false;
    if (WidgetService->setWidgetRect(Context,style.handle,&child)!=Result::Success) return false;
    style.appliedHeight=child.height;
    return true;
}

auto (*FitNoteInput)(NativeNoteStyle&) noexcept -> bool = FitNativeNoteInput;
