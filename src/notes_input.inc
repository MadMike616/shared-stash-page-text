bool ConfigDirty{};
auto (*WriteConfigSnapshot)() noexcept -> bool = PersistConfig;
bool FlushConfig() noexcept {
    if (!ConfigDirty) return true;
    if (!WriteConfigSnapshot()) return false;
    ConfigDirty = false;
    return true;
}

std::string_view LimitNoteUtf8(std::string_view text) noexcept {
    if (text.size() <= MaximumNoteBytes) return text;
    std::size_t end = MaximumNoteBytes;
    while (end && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end;
    return text.substr(0, end);
}

void ResetNativeNoteHandles() noexcept {
    InvalidateNoteBridge();
    if (Context && WidgetService && WidgetService->releaseHandle) {
        for (auto& style : NoteStyles) if (style.handle)
            (void)WidgetService->releaseHandle(Context, style.handle);
        if (NoteRoot) (void)WidgetService->releaseHandle(Context, NoteRoot);
    }
    for (auto& style : NoteStyles) style.handle = D2RL::Widgets::InvalidHandle;
    NoteRoot = D2RL::Widgets::InvalidHandle;
    VisibleNoteStyle = MaximumPageCount;
    NoteVisibilityDirty = true;
    NoteGeometryDirty = true;
    EditorPage = 0;
    LastNativeNoteText.clear();
}

bool SavePageInput() noexcept {
    using namespace D2RL::Widgets;
    if (IgnoreEditorChanges) return true;
    if (!Context || !WidgetService || !EditorPage || EditorPage > ConfiguredPageCount
            || VisibleNoteStyle >= NoteStyles.size()) return FlushConfig();
    const auto handle = NoteStyles[VisibleNoteStyle].handle;
    if (!handle) return FlushConfig();
    std::array<char, MaximumNoteBytes * 4 + 1> buffer{};
    std::uint32_t required{};
    const auto read = WidgetService->getInputText(Context, handle, buffer.data(),
        static_cast<std::uint32_t>(buffer.size()), &required);
    if (read == Result::StaleHandle || read == Result::NotFound) {
        ResetNativeNoteHandles();
        return FlushConfig();
    }
    if (read == Result::OwnerInactive) return FlushConfig();
    if (read != Result::Success || required > buffer.size()) return false;
    const auto terminator = std::find(buffer.begin(), buffer.end(), '\0');
    if (terminator == buffer.end()) return false;
    try {
        const std::string_view input(buffer.data(), static_cast<std::size_t>(terminator - buffer.begin()));
        const std::string limited(LimitNoteUtf8(input));
        if (limited.size() != input.size()) {
            IgnoreEditorChanges = true;
            const auto result = WidgetService->setInputText(Context, handle, limited.c_str());
            IgnoreEditorChanges = false;
            if (result != Result::Success) return false;
        }
        {
            std::lock_guard lock(RenderSnapshotMutex);
            auto& note = Pages[EditorPage - 1].text;
            if (note != limited) { note = limited; ConfigDirty = true; }
        }
        LastNativeNoteText = limited;
        return FlushConfig();
    } catch (...) {
        IgnoreEditorChanges = false;
        if (Context) Context->LogError("SharedStashPageText: native input could not be saved; changes will retry.");
        return false;
    }
}

bool HideNativeNoteStyle(std::size_t index) noexcept {
    using namespace D2RL::Widgets;
    auto& style = NoteStyles[index];
    if (!style.handle && WidgetService->findWidget(Context, NoteRoot, style.name.c_str(), &style.handle) != Result::Success)
        return false;
    // Both flags matter: a hidden editor must not remain a focus/input target.
    const auto disabled = WidgetService->setWidgetEnabled(Context, style.handle, false);
    const auto hidden = WidgetService->setWidgetVisible(Context, style.handle, false);
    const auto released = WidgetService->releaseHandle(Context, style.handle);
    style.handle = InvalidHandle;
    return disabled == Result::Success && hidden == Result::Success && released == Result::Success;
}

bool ShowOnlyNativeNoteStyle(std::size_t index) noexcept {
    using namespace D2RL::Widgets;
    if (NoteVisibilityDirty) {
        // Opening the panel reactivates all descendants, including fields that
        // started with visible:false. Apply the mask after every native open.
        // Release temporary handles so even 1,000 distinct colors remain bounded.
        WidgetHandle background{};
        if (WidgetService->findWidget(Context, NoteRoot, "NoteBackground", &background) != Result::Success) return false;
        const auto disabled = WidgetService->setWidgetEnabled(Context, background, false);
        const auto released = WidgetService->releaseHandle(Context, background);
        if (disabled != Result::Success || released != Result::Success) return false;
        for (std::size_t i = 0; i < NoteStyles.size(); ++i)
            if (i != index && !HideNativeNoteStyle(i)) return false;
    } else if (VisibleNoteStyle < NoteStyles.size() && VisibleNoteStyle != index) {
        if (!HideNativeNoteStyle(VisibleNoteStyle)) return false;
    }
    const auto handle = NoteStyles[index].handle;
    if (WidgetService->setWidgetEnabled(Context, handle, true) != Result::Success
            || WidgetService->setWidgetVisible(Context, handle, true) != Result::Success) return false;
    NoteVisibilityDirty = false;
    return true;
}

bool UpdateNativeNoteText(std::string_view text, const std::array<std::uint8_t, 3>& color) noexcept {
    using namespace D2RL::Widgets;
    if (!Context || !WidgetService) return false;
    State rootState{};
    if (NoteRoot && WidgetService->getWidgetState(Context, NoteRoot, &rootState) != Result::Success)
        ResetNativeNoteHandles();
    if (!NoteRoot && WidgetService->findPanel(Context, "shared-stash-page-text/Notes", &NoteRoot) != Result::Success)
        return false;
    auto found = std::find_if(NoteStyles.begin(), NoteStyles.end(),
        [&color](const auto& style) { return !style.custom && style.color == color; });
    if (found == NoteStyles.end()) found=std::find_if(NoteStyles.begin(),NoteStyles.end(),
        [](const auto& style) { return style.custom; });
    if (found == NoteStyles.end()) return false;
    const auto index = static_cast<std::size_t>(found - NoteStyles.begin());
    auto& style = *found;
    const bool reacquired = !style.handle;
    if (reacquired) {
        if (WidgetService->findWidget(Context, NoteRoot, style.name.c_str(), &style.handle) != Result::Success) return false;
        if (WidgetService->setWidgetEventMessage(Context, style.handle, EventKind::InputChanged, PluginId, "Edit") != Result::Success
                || WidgetService->setWidgetEventMessage(Context, style.handle, EventKind::InputReturn, PluginId, "Commit") != Result::Success
                || WidgetService->setWidgetEnabled(Context, style.handle, true) != Result::Success) {
            (void)WidgetService->releaseHandle(Context, style.handle);
            style.handle = InvalidHandle;
            return false;
        }
    }
    const bool changedStyle = VisibleNoteStyle != index || reacquired;
    // Native panel initialization resets effective margins after reading JSON.
    // Set both resolution caches as well, so later native resolution changes
    // cannot restore margins that reject all letters in the compact field.
    if ((changedStyle || NoteVisibilityDirty) && !PrepareNoteInput(style.name.c_str())) return false;
    if (style.custom && (changedStyle || NoteVisibilityDirty || style.color!=color)) {
        if (!SetNoteInputColor(style.name.c_str(),color)) return false;
        style.color=color;
    }
    if ((changedStyle || NoteVisibilityDirty || NoteGeometryDirty) && !FitNoteInput(style)) return false;
    NoteGeometryDirty=false;
    const bool loadText = changedStyle || EditorPage != CurrentPage || LastNativeNoteText != text;
    if (loadText || NoteVisibilityDirty) {
        try {
            std::string ownedText(text);
            if (loadText) {
                IgnoreEditorChanges = true;
                const auto written = WidgetService->setInputText(Context, style.handle, ownedText.c_str());
                IgnoreEditorChanges = false;
                if (written != Result::Success) {
                    if (written == Result::StaleHandle) style.handle = InvalidHandle;
                    return false;
                }
            }
            if ((changedStyle || NoteVisibilityDirty) && !ShowOnlyNativeNoteStyle(index)) return false;
            VisibleNoteStyle = index;
            EditorPage = CurrentPage;
            LastNativeNoteText = std::move(ownedText);
        } catch (...) { IgnoreEditorChanges = false; return false; }
    }
    return true;
}
