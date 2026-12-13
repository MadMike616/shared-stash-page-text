using NoteRgb=std::array<std::uint8_t,3>;
constexpr std::array<NoteRgb,16> NoteColorPresets{{
    {240,240,240},{99,99,99},{65,105,225},{255,255,0},{0,255,0},{165,146,99},{255,165,0},{255,70,70},
    {121,215,255},{255,210,127},{200,130,255},{255,120,190},{50,210,170},{160,210,60},{200,150,110},{30,30,30}}};
constexpr int PickerWidth=660,PickerHeight=570;
constexpr std::array<const char*,29> PickerNames{{"Border","Background","Title","Preview","Hex",
    "RLabel","GLabel","BLabel","RTrack","GTrack","BTrack","Apply","Cancel",
    "Swatch0","Swatch1","Swatch2","Swatch3","Swatch4","Swatch5","Swatch6","Swatch7",
    "Swatch8","Swatch9","Swatch10","Swatch11","Swatch12","Swatch13","Swatch14","Swatch15"}};
struct NotePickerCommand { std::uint64_t generation{};int kind{},channel{},value{}; };
std::atomic_size_t ColorPickerOpenPage{};
std::atomic_uint ColorPickerAction{}; // 1 cancel, 2 apply
std::atomic_bool ColorPickerVisible{},ColorPickerEatLeftUp{},ColorPickerEatRightUp{};
std::atomic_int ColorPickerDragChannel{-1};
std::array<NotePickerCommand,64> ColorPickerCommands;
std::size_t ColorPickerCommandCount{};
std::uint64_t ColorPickerGeneration{};
std::array<D2RL::Widgets::ScreenRect,29> ColorPickerHitRects;
D2RL::Widgets::ScreenRect ColorPickerHitRoot{};
std::string ColorPickerLayout;
D2RL::Resources::RegistrationHandle ColorPickerResource{};
D2RL::Panels::RegistrationHandle ColorPickerPanel{};
struct NotePickerUi {
    bool open{},dirty{};
    std::size_t page{};
    NoteRgb draft{};
    D2RL::Widgets::WidgetHandle root{};
    std::array<D2RL::Widgets::WidgetHandle,29> widgets{};
    float width{},height{};
} Picker;

bool PickerContains(const D2RL::Widgets::ScreenRect& rect,float x,float y) noexcept {
    return rect.width>0 && rect.height>0 && x>=rect.x && y>=rect.y && x<rect.x+rect.width && y<rect.y+rect.height;
}
int PickerChannelAt(const D2RL::Widgets::ScreenRect& rect,float x) noexcept {
    const float pad=rect.height*0.15F, width=rect.width-2*pad;
    if (width<=0 || !std::isfinite(x)) return 0;
    return std::clamp(static_cast<int>(std::lround((x-rect.x-pad)*255.0F/width)),0,255);
}
void QueuePickerCommand(int kind,int channel,int value) noexcept {
    std::lock_guard lock(NoteBridgeMutex);
    if (!ColorPickerVisible.load()) return;
    const NotePickerCommand command{ColorPickerGeneration,kind,channel,value};
    if (ColorPickerCommandCount<ColorPickerCommands.size()) ColorPickerCommands[ColorPickerCommandCount++]=command;
    else ColorPickerCommands.back()=command; // retain the latest drag position
}
bool HandleNoteColorPickerMessage(MSG& message,NoteBridgeModifiers modifiers) noexcept {
    if (message.message==WM_RBUTTONUP && ColorPickerEatRightUp.exchange(false)) { message.message=WM_NULL;return true; }
    if (message.message==WM_LBUTTONUP && ColorPickerEatLeftUp.exchange(false)) {
        ColorPickerDragChannel.store(-1);message.message=WM_NULL;return true;
    }
    if (!ColorPickerVisible.load()) {
        if (message.message==WM_RBUTTONDOWN) {
            const auto x=static_cast<short>(LOWORD(message.lParam)),y=static_cast<short>(HIWORD(message.lParam));
            std::size_t page{};bool inside{};
            { std::lock_guard lock(NoteBridgeMutex);inside=NoteBridgeVisible.load() && PickerContains(NoteBridgeBounds,static_cast<float>(x),static_cast<float>(y));page=NoteBridgeCurrent.page; }
            if (inside && page && page<=MaximumPageCount) {
                ColorPickerOpenPage.store(page);CommitPending.store(true);DisarmNoteBridge();
                ColorPickerEatRightUp.store(true);message.message=WM_NULL;return true;
            }
        }
        return false;
    }
    if (message.message==WM_KEYDOWN || message.message==WM_SYSKEYDOWN) {
        if (message.wParam==VK_ESCAPE) { ColorPickerAction.store(1);message.message=WM_NULL;return true; }
        if ((message.wParam>=VK_F1 && message.wParam<=VK_F24) || modifiers.windows || modifiers.alt || modifiers.control) {
            ColorPickerAction.store(1);return false;
        }
        if (IsNoteCharacterKey(message.wParam,{})) { message.message=WM_NULL;return true; }
    }
    if ((message.message==WM_CHAR || message.message==WM_SYSCHAR) && message.wParam>=32) { message.message=WM_NULL;return true; }
    if (message.message==WM_RBUTTONDOWN) {
        ColorPickerAction.store(1);ColorPickerEatRightUp.store(true);message.message=WM_NULL;return true;
    }
    if (message.message==WM_LBUTTONDOWN || message.message==WM_MOUSEMOVE) {
        if (message.message==WM_LBUTTONDOWN) { ColorPickerEatLeftUp.store(false);ColorPickerDragChannel.store(-1); }
        const auto x=static_cast<float>(static_cast<short>(LOWORD(message.lParam)));
        const auto y=static_cast<float>(static_cast<short>(HIWORD(message.lParam)));
        std::array<D2RL::Widgets::ScreenRect,29> rects;D2RL::Widgets::ScreenRect root;
        { std::lock_guard lock(NoteBridgeMutex);rects=ColorPickerHitRects;root=ColorPickerHitRoot; }
        if (message.message==WM_MOUSEMOVE) {
            const int channel=ColorPickerDragChannel.load();
            if (channel<0 || channel>2) return false;
            if (!(message.wParam&MK_LBUTTON)) { ColorPickerDragChannel.store(-1);return false; }
            QueuePickerCommand(1,channel,PickerChannelAt(rects[8+channel],x));message.message=WM_NULL;return true;
        }
        if (!PickerContains(root,x,y)) ColorPickerAction.store(1);
        else {
            // Native buttons own their normal mouse/focus behavior.
            if (PickerContains(rects[11],x,y) || PickerContains(rects[12],x,y)) return false;
            for (int i=0;i<16;++i) if (PickerContains(rects[13+i],x,y)) { QueuePickerCommand(0,0,i);break; }
            for (int i=0;i<3;++i) if (PickerContains(rects[8+i],x,y)) {
                ColorPickerDragChannel.store(i);QueuePickerCommand(1,i,PickerChannelAt(rects[8+i],x));break;
            }
        }
        ColorPickerEatLeftUp.store(true);message.message=WM_NULL;return true;
    }
    if (message.message==WM_MOUSEWHEEL) { message.message=WM_NULL;return true; }
    return false;
}

std::string PickerRectJson(int x,int y,int width,int height) {
    return "{\"x\":"+std::to_string(x)+",\"y\":"+std::to_string(y)+",\"width\":"+std::to_string(width)+",\"height\":"+std::to_string(height)+"}";
}
std::string BuildNoteColorPickerLayout() {
    // Modal inherits Panel and owns native hover/focus routing while open.
    // Keep its native priority; a regular Panel leaves item hover behind it.
    std::string json=R"({"type":"Modal","name":"shared-stash-page-text/ColorPicker","fields":{"drawTint":false,"isDismissable":false,"defaultWidget":"Apply","rect":{"x":0,"y":0,"width":660,"height":570}},"children":[)";
    bool first=true;
    const auto rectangle=[&](const char* name,int x,int y,int width,int height,float r,float g,float b,float a) {
        if (!first) json+=',';first=false;
        json+="{\"type\":\"RectangleWidget\",\"name\":";AppendQuoted(json,name);
        json+=",\"fields\":{\"rect\":"+PickerRectJson(x,y,width,height)+",\"color\":["+std::to_string(r)+","+std::to_string(g)+","+std::to_string(b)+","+std::to_string(a)+"]}}";
    };
    const auto label=[&](const char* name,const char* text,int x,int y,int width,int height) {
        if (!first) json+=',';first=false;
        json+="{\"type\":\"TextBoxWidget\",\"name\":";AppendQuoted(json,name);
        json+=",\"fields\":{\"rect\":"+PickerRectJson(x,y,width,height)+",\"text\":";AppendQuoted(json,text);
        json+=R"(,"style":{"pointSize":28,"fontColor":"$FontColorWhite","alignment":{"h":"center","v":"center"},"options":{"lineWrap":false}}}})";
    };
    rectangle("Border",0,0,660,570,0.48F,0.39F,0.22F,1);
    rectangle("Background",3,3,654,564,0.018F,0.016F,0.014F,0.98F);
    label("Title","Note color",24,10,612,52);
    rectangle("Preview",32,72,128,44,0,0,0,0);
    label("Hex","#FFFFFF",180,72,450,44);
    for (int i=0;i<16;++i) {
        const auto color=NoteColorPresets[i];
        rectangle(PickerNames[13+i],32+(i%8)*74,134+(i/8)*58,62,44,color[0]/255.0F,color[1]/255.0F,color[2]/255.0F,1);
    }
    for (int i=0;i<3;++i) {
        label(PickerNames[5+i],i==0?"R 255":i==1?"G 255":"B 255",22,258+i*62,108,52);
        rectangle(PickerNames[8+i],144,262+i*62,480,44,0,0,0,0);
    }
    for (int i=0;i<2;++i) {
        json+=",{\"type\":\"ButtonWidget\",\"name\":";AppendQuoted(json,i==0?"Apply":"Cancel");
        // Button sprites keep their native artwork size. Scale the complete
        // widget, including text/hitbox, instead of only narrowing its rect.
        json+=",\"fields\":{\"rect\":{\"x\":"+std::to_string(32+i*310)
            +R"(,"y":482,"width":522,"height":102,"scale":0.55})";
        json+=R"(,"filename":"Panel\\Modals\\ModalButton","pressedFrame":1,"disabledFrame":2,"hoveredFrame":3,"text/style":{"pointSize":44,"alignment":{"h":"center","v":"center"}},"textColor":"$FontColorWhite","textString":)";
        AppendQuoted(json,i==0?"Apply":"Cancel");json+="}}";
    }
    json+="]}";return json;
}
bool RegisterNoteColorPicker() {
    ColorPickerLayout=BuildNoteColorPickerLayout();
    const D2RL::Resources::ResourceRegistration resource{.structSize=D2RL::Resources::ResourceRegistrationSize,
        .path="data/global/ui/layouts/shared-stash-page-text/ColorPickerhd.json",.bytes=ColorPickerLayout.data(),.byteCount=ColorPickerLayout.size()};
    if (ResourceService->registerResource(Context,&resource,&ColorPickerResource)!=D2RL::Resources::Result::Success || !ColorPickerResource) return false;
    const D2RL::Panels::PanelRegistration panel{.structSize=D2RL::Panels::PanelRegistrationSize,
        .flags=D2RL::Panels::PanelFlags::CloseOnEscape,.localId="ColorPicker"};
    return PanelService->registerPanel(Context,&panel,&ColorPickerPanel)==D2RL::Panels::Result::Success && ColorPickerPanel;
}
void ReleaseNotePickerHandles() noexcept {
    if (Context && WidgetService) {
        for (auto handle : Picker.widgets) if (handle) WidgetService->releaseHandle(Context,handle);
        if (Picker.root) WidgetService->releaseHandle(Context,Picker.root);
    }
    Picker.widgets.fill(0);Picker.root=0;
}
void CloseNoteColorPicker() noexcept {
    ColorPickerOpenPage.store(0);
    ColorPickerVisible.store(false);ColorPickerDragChannel.store(-1);ColorPickerAction.store(0);
    { std::lock_guard lock(NoteBridgeMutex);++ColorPickerGeneration;ColorPickerCommandCount=0; }
    if (Context && PanelService && ColorPickerPanel && Picker.open) PanelService->closePanel(Context,ColorPickerPanel);
    ReleaseNotePickerHandles();Picker.open=false;Picker.page=0;
}
void UnregisterNoteColorPicker() noexcept {
    CloseNoteColorPicker();ColorPickerOpenPage.store(0);
    if (Context && PanelService && ColorPickerPanel) PanelService->unregisterPanel(Context,ColorPickerPanel);
    if (Context && ResourceService && ColorPickerResource) ResourceService->unregisterResource(Context,ColorPickerResource);
    ColorPickerPanel=0;ColorPickerResource=0;ColorPickerLayout.clear();
}
D2RL::Widgets::Rect NotePickerPlacement(float width,float height) noexcept {
    const auto note=NativeNoteLayoutRect();
    const int viewWidth=height>0?static_cast<int>(NativeLayoutHeight*width/height):3840;
    const int x=std::clamp(note.x+note.width/2-PickerWidth/2,12,(std::max)(12,viewWidth-PickerWidth-12));
    const int y=std::clamp(note.y+note.height+18,12,NativeLayoutHeight-PickerHeight-12);
    return {x,y,PickerWidth,PickerHeight};
}
bool CacheNotePickerBounds(float width,float height) noexcept {
    using namespace D2RL::Widgets;
    const auto rect=NotePickerPlacement(width,height);
    if (WidgetService->setWidgetRect(Context,Picker.root,&rect)!=Result::Success) return false;
    std::array<ScreenRect,29> bounds{};ScreenRect root{};
    if (WidgetService->getWidgetScreenRect(Context,Picker.root,&root)!=Result::Success) return false;
    for (std::size_t i=0;i<bounds.size();++i)
        if (WidgetService->getWidgetScreenRect(Context,Picker.widgets[i],&bounds[i])!=Result::Success) return false;
    { std::lock_guard lock(NoteBridgeMutex);ColorPickerHitRects=bounds;ColorPickerHitRoot=root; }
    Picker.width=width;Picker.height=height;return true;
}
bool OpenNoteColorPicker(std::size_t page,const D2RL::Overlay::Frame* frame) noexcept {
    using namespace D2RL::Widgets;
    if (!page || page>ConfiguredPageCount || page!=CurrentPage || !SavePageInput()) return false;
    CloseNoteColorPicker();
    if (!ColorPickerPanel || PanelService->openPanel(Context,ColorPickerPanel)!=D2RL::Panels::Result::Success) return false;
    Picker.open=true;Picker.page=page;Picker.draft=Pages[page-1].color;Picker.dirty=true;
    if (WidgetService->findPanel(Context,"shared-stash-page-text/ColorPicker",&Picker.root)!=Result::Success) { CloseNoteColorPicker();return false; }
    for (std::size_t i=0;i<PickerNames.size();++i) {
        if (WidgetService->findWidget(Context,Picker.root,PickerNames[i],&Picker.widgets[i])!=Result::Success
                || WidgetService->setWidgetEnabled(Context,Picker.widgets[i],i==11 || i==12)!=Result::Success) {
            CloseNoteColorPicker();return false;
        }
    }
    if (WidgetService->setWidgetEventMessage(Context,Picker.widgets[11],EventKind::Click,PluginId,"ColorApply")!=Result::Success
            || WidgetService->setWidgetEventMessage(Context,Picker.widgets[12],EventKind::Click,PluginId,"ColorCancel")!=Result::Success
            || !CacheNotePickerBounds(frame->screenWidth,frame->screenHeight)) { CloseNoteColorPicker();return false; }
    if (WidgetService->focusWidget) WidgetService->focusWidget(Context,Picker.widgets[11]);
    DisarmNoteBridge();ColorPickerVisible.store(true);return true;
}
void UpdateNoteColorPicker(const D2RL::Overlay::Frame* frame) noexcept {
    const auto requested=ColorPickerOpenPage.exchange(0);
    if (requested && !OpenNoteColorPicker(requested,frame))
        Context->LogWarn("SharedStashPageText: the note color picker could not open; right-click again to retry.");
    if (!Picker.open) return;
    D2RL::Panels::PanelInfo info{.structSize=D2RL::Panels::PanelInfoSize};
    if (Picker.page!=CurrentPage || !StashOpen || !SharedTabSelected
            || PanelService->getPanelInfo(Context,ColorPickerPanel,&info)!=D2RL::Panels::Result::Success
            || info.presentationState!=D2RL::Panels::PresentationState::Open) { CloseNoteColorPicker();return; }
    std::array<NotePickerCommand,64> commands{};std::size_t count{};std::uint64_t generation{};
    { std::lock_guard lock(NoteBridgeMutex);count=ColorPickerCommandCount;std::copy_n(ColorPickerCommands.begin(),count,commands.begin());ColorPickerCommandCount=0;generation=ColorPickerGeneration; }
    for (std::size_t i=0;i<count;++i) {
        const auto& command=commands[i];if (command.generation!=generation) continue;
        if (command.kind==0 && command.value>=0 && command.value<16) Picker.draft=NoteColorPresets[command.value];
        else if (command.kind==1 && command.channel>=0 && command.channel<3) Picker.draft[command.channel]=static_cast<std::uint8_t>(std::clamp(command.value,0,255));
        Picker.dirty=true;
    }
    const auto action=ColorPickerAction.exchange(0);
    if (action==1) { CloseNoteColorPicker();return; }
    if (action==2) {
        if (!SavePageInput()) { ColorPickerAction.store(2);return; }
        if (Pages[Picker.page-1].color!=Picker.draft) {
            { std::lock_guard lock(RenderSnapshotMutex);Pages[Picker.page-1].color=Picker.draft;ConfigDirty=true; }
            FlushConfig();
        }
        CloseNoteColorPicker();return;
    }
    if ((Picker.width!=frame->screenWidth || Picker.height!=frame->screenHeight)
            && !CacheNotePickerBounds(frame->screenWidth,frame->screenHeight)) { CloseNoteColorPicker();return; }
    if (Picker.dirty) {
        try {
            const auto hex=ColorText(Picker.draft);
            bool okay=WidgetService->setText(Context,Picker.widgets[4],hex.c_str())==D2RL::Widgets::Result::Success;
            for (int i=0;i<3;++i) {
                const std::string label=std::string(1,"RGB"[i])+" "+std::to_string(Picker.draft[i]);
                okay=WidgetService->setText(Context,Picker.widgets[5+i],label.c_str())==D2RL::Widgets::Result::Success && okay;
            }
            if (!okay) { CloseNoteColorPicker();return; }
            Picker.dirty=false;
        } catch (...) { CloseNoteColorPicker(); }
    }
}
void DrawPickerFill(const D2RL::Overlay::Frame* frame,float x,float y,float width,float height,NoteRgb color) noexcept {
    if (width<=0 || height<=0) return;
    const D2RL::Overlay::FilledRectangleRequest draw{.structSize=D2RL::Overlay::FilledRectangleRequestSize,
        .canvas=frame->canvas,.rect={x,y,x+width,y+height},
        .color={color[0]/255.0F,color[1]/255.0F,color[2]/255.0F,1}};
    OverlayService->drawFilledRectangle(Context,&draw);
}
void DrawNoteColorPicker(const D2RL::Overlay::Frame* frame) noexcept {
    if (!Picker.open || !ColorPickerVisible.load() || !OverlayService->drawFilledRectangle) return;
    std::array<D2RL::Widgets::ScreenRect,29> rects;
    { std::lock_guard lock(NoteBridgeMutex);rects=ColorPickerHitRects; }
    const auto preview=rects[3];DrawPickerFill(frame,preview.x,preview.y,preview.width,preview.height,Picker.draft);
    for (int channel=0;channel<3;++channel) {
        const auto rect=rects[8+channel];const float pad=rect.height*0.15F,width=rect.width-2*pad;
        for (int segment=0;segment<16;++segment) {
            auto color=Picker.draft;color[channel]=static_cast<std::uint8_t>(segment*255/15);
            DrawPickerFill(frame,rect.x+pad+width*segment/16,rect.y+rect.height*0.3F,width/16+0.5F,rect.height*0.4F,color);
        }
        const float x=rect.x+pad+width*Picker.draft[channel]/255.0F;
        DrawPickerFill(frame,x-rect.height*0.10F,rect.y+rect.height*0.08F,rect.height*0.20F,rect.height*0.84F,{240,240,240});
        DrawPickerFill(frame,x-rect.height*0.04F,rect.y+rect.height*0.15F,rect.height*0.08F,rect.height*0.70F,{20,20,20});
    }
}
