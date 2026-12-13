bool PickerMockOpen{},PickerFailWrite{};
int PickerReleases{},PickerColorWrites{},PickerDraws{};
NoteRgb PickerWrittenColor{};
D2RL::Widgets::Rect PickerMockRoot{};
std::string PickerMockText="One";
std::array<std::string,29> PickerMockLabels;

void CheckNativeColorWriteBounds() {
    std::array<std::byte,0x100> manager{},panel{};
    std::array<std::byte,0x14C8> input{},other{};
    std::array<std::byte*,1> roots{panel.data()};std::array<std::byte*,2> children{input.data(),other.data()};
    const auto put=[]<class T,std::size_t N>(std::array<std::byte,N>& object,std::size_t offset,const T& value) {
        std::memcpy(object.data()+offset,&value,sizeof(value));
    };
    const auto name=[&]<std::size_t N>(std::array<std::byte,N>& object,const char* text) {
        put(object,8,text);put(object,0x10,std::strlen(text));
    };
    name(manager,"PanelManager");name(panel,"shared-stash-page-text/Notes");name(input,"NoteCustom");name(other,"Other");
    put(manager,0x58,roots.data());put(manager,0x60,roots.size());put(panel,0x30,manager.data());
    put(panel,0x58,children.data());put(panel,0x60,children.size());put(input,0x30,panel.data());
    put(input,0,std::uintptr_t{NativeInputVtableRva});
    const auto before=input,foreign=other;
    Check(WriteOwnedNoteColor(manager.data(),0,"NoteCustom",{17,83,199}),"owned native color could not be updated");
    auto expected=before;const std::array<std::uint32_t,4> rgba{17,83,199,255};
    std::memcpy(expected.data()+0x660,rgba.data(),sizeof(rgba));std::memcpy(expected.data()+0x70C,rgba.data(),sizeof(rgba));
    Check(input==expected && other==foreign,"RGB update changed another field or widget");
    input=before;name(panel,"foreign/Panel");const auto denied=input;
    Check(!WriteOwnedNoteColor(manager.data(),0,"NoteCustom",{1,2,3}) && input==denied,"foreign panel color was modified");
    name(panel,"shared-stash-page-text/Notes");put(input,0x70C,std::uint32_t{999});const auto invalid=input;
    Check(!WriteOwnedNoteColor(manager.data(),0,"NoteCustom",{1,2,3}) && input==invalid,"unknown color layout was modified");
}

void CheckNotePickerFeature() {
    CheckNativeColorWriteBounds();
    const D2RL::Widgets::ScreenRect track{100,50,300,30};
    Check(PickerChannelAt(track,-1000)==0 && PickerChannelAt(track,10000)==255 && PickerChannelAt(track,250)==128,
        "RGB slider mapping does not clamp its endpoints or preserve the middle");
    for (const auto dimensions : {std::pair{1920.0F,1080.0F},std::pair{2560.0F,1440.0F},std::pair{3840.0F,2160.0F},std::pair{5120.0F,1440.0F}}) {
        const auto placement=NotePickerPlacement(dimensions.first,dimensions.second);
        Check(placement.x>=0 && placement.y>=0 && placement.x+placement.width<=NativeLayoutHeight*dimensions.first/dimensions.second
            && placement.y+placement.height<=NativeLayoutHeight,"picker placement leaves the visible viewport");
    }
    ParseConfig("page_count=3\nwindow_x=604\nwindow_y=20\nwindow_width=226\nwindow_height=38\nanchor_x=0\nanchor_y=0\nfont_size=23\n[pages.1]\ntext=\"One\"\ncolor=\"#123456\"\n[pages.2]\ntext=\"Two\"\ncolor=\"#ABCDEF\"\n[pages.3]\ntext=\"Three\"\ncolor=\"#123456\"\n[iht]\nexclude=true\n");
    BuildLayout();D2RL::PluginContext context{};Context=&context;WriteConfigSnapshot=Store;
    D2RL::WidgetService widgets{};D2RL::PanelService panels{};D2RL::OverlayService overlay{};
    widgets.findPanel=[](const D2RL::PluginContext*,const char* name,D2RL::Widgets::WidgetHandle* h) noexcept {
        *h=std::strcmp(name,"shared-stash-page-text/ColorPicker")==0?5000:1;return D2RL::Widgets::Result::Success;
    };
    widgets.findWidget=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle parent,const char* name,D2RL::Widgets::WidgetHandle* h) noexcept {
        if (parent==5000) {
            const auto found=std::find_if(PickerNames.begin(),PickerNames.end(),[&](const char* n){return std::strcmp(n,name)==0;});
            *h=5001+static_cast<std::size_t>(found-PickerNames.begin());
        } else {
            const auto found=std::find_if(NoteStyles.begin(),NoteStyles.end(),[&](const auto& style){return style.name==name;});
            *h=std::strcmp(name,"NoteBackground")==0?2:10+static_cast<std::size_t>(found-NoteStyles.begin());
        }
        return D2RL::Widgets::Result::Success;
    };
    widgets.getWidgetState=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle,D2RL::Widgets::State* state) noexcept {
        *state={true,true,false};return D2RL::Widgets::Result::Success;
    };
    widgets.getWidgetScreenRect=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle h,D2RL::Widgets::ScreenRect* rect) noexcept {
        if (h==5000) *rect={300,50,440,380};
        else *rect={320+static_cast<float>((h-5001)%8)*45,100+static_cast<float>((h-5001)/8)*60,40,30};
        return D2RL::Widgets::Result::Success;
    };
    widgets.setWidgetRect=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle h,const D2RL::Widgets::Rect* rect) noexcept {
        if (h==5000) PickerMockRoot=*rect;return D2RL::Widgets::Result::Success;
    };
    widgets.setWidgetEnabled=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle,bool) noexcept {return D2RL::Widgets::Result::Success;};
    widgets.setWidgetVisible=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle,bool) noexcept {return D2RL::Widgets::Result::Success;};
    widgets.setWidgetEventMessage=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle,D2RL::Widgets::EventKind,const char*,const char*) noexcept {return D2RL::Widgets::Result::Success;};
    widgets.releaseHandle=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle) noexcept {++PickerReleases;return D2RL::Widgets::Result::Success;};
    widgets.setText=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle h,const char* text) noexcept {
        if (PickerFailWrite) return D2RL::Widgets::Result::Busy;
        PickerMockLabels[h-5001]=text;return D2RL::Widgets::Result::Success;
    };
    widgets.getInputText=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle,char* text,std::uint32_t size,std::uint32_t* needed) noexcept {
        *needed=static_cast<std::uint32_t>(PickerMockText.size()+1);
        if (size<*needed) return D2RL::Widgets::Result::BufferTooSmall;
        std::memcpy(text,PickerMockText.c_str(),*needed);return D2RL::Widgets::Result::Success;
    };
    widgets.setInputText=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle,const char* text) noexcept {
        PickerMockText=text;return D2RL::Widgets::Result::Success;
    };
    panels.openPanel=[](const D2RL::PluginContext*,D2RL::Panels::RegistrationHandle) noexcept {PickerMockOpen=true;return D2RL::Panels::Result::Success;};
    panels.closePanel=[](const D2RL::PluginContext*,D2RL::Panels::RegistrationHandle) noexcept {PickerMockOpen=false;return D2RL::Panels::Result::Success;};
    panels.getPanelInfo=[](const D2RL::PluginContext*,D2RL::Panels::RegistrationHandle,D2RL::Panels::PanelInfo* info) noexcept {
        info->presentationState=PickerMockOpen?D2RL::Panels::PresentationState::Open:D2RL::Panels::PresentationState::Closed;return D2RL::Panels::Result::Success;
    };
    overlay.drawFilledRectangle=[](const D2RL::PluginContext*,const D2RL::Overlay::FilledRectangleRequest*) noexcept {
        ++PickerDraws;return D2RL::Overlay::Result::Success;
    };
    SetNoteInputColor=[](const char*,const NoteRgb& color) noexcept {++PickerColorWrites;PickerWrittenColor=color;return true;};
    WidgetService=&widgets;PanelService=&panels;OverlayService=&overlay;ColorPickerPanel=2;
    NoteRoot=1;VisibleNoteStyle=0;NoteStyles[0].handle=10;EditorPage=CurrentPage=1;StashOpen=SharedTabSelected=true;
    Active.store(true);PageNoteRenderEnabled.store(true);NoteBridgeWindow.store(reinterpret_cast<HWND>(1));
    NoteBridgeVisible.store(true);NoteBridgeBounds={100,50,180,32};NoteBridgeCurrent.page=1;
    D2RL::Overlay::Frame frame{.structSize=D2RL::Overlay::FrameSize,.screenWidth=2560,.screenHeight=1440};
    MSG right{};right.hwnd=reinterpret_cast<HWND>(1);right.message=WM_RBUTTONDOWN;right.lParam=MAKELPARAM(120,60);
    Check(HandleNoteBridgeMessage(right,{}) && right.message==WM_NULL && ColorPickerOpenPage.load()==1 && CommitPending.load(),
        "right-click on a defocused visible note did not request its page color picker and release note focus");
    CommitPending.store(false);UpdateNoteColorPicker(&frame);
    Check(Picker.open && Picker.page==1 && Picker.draft==Pages[0].color,"picker did not load the current page color");
    Check(PickerMockLabels[4]=="#123456" && PickerMockLabels[5]=="R 18","picker RGB/hex labels are not its actual draft color");
    const auto original=Pages[0].color;
    QueuePickerCommand(0,0,3);UpdateNoteColorPicker(&frame);
    Check(Picker.draft==NoteColorPresets[3] && Pages[0].color==original,"preset selection changed saved color before Apply");
    QueuePickerCommand(1,0,17);QueuePickerCommand(1,1,83);QueuePickerCommand(1,2,199);UpdateNoteColorPicker(&frame);
    Check(Picker.draft==NoteRgb{17,83,199} && PickerMockLabels[4]=="#1153C7","custom RGB draft or visible hex value is wrong");
    DrawNoteColorPicker(&frame);Check(PickerDraws==55,"picker gradients, handles and preview were not drawn together");
    ColorPickerAction.store(1);UpdateNoteColorPicker(&frame);
    Check(!Picker.open && Pages[0].color==original && PickerReleases==30,"Cancel changed color or leaked picker handles");
    ColorPickerOpenPage.store(1);UpdateNoteColorPicker(&frame);QueuePickerCommand(1,0,17);QueuePickerCommand(1,1,83);QueuePickerCommand(1,2,199);
    ColorPickerAction.store(2);UpdateNoteColorPicker(&frame);
    Check(!Picker.open && Pages[0].color==NoteRgb{17,83,199} && Saved.find("#1153C7")!=std::string::npos,
        "Apply did not update and persist the bound page color");
    Check(UpdateNativeNoteText(Pages[0].text,Pages[0].color) && NoteStyles[VisibleNoteStyle].custom && PickerWrittenColor==Pages[0].color,
        "a new RGB color required restarting or did not reach the custom native input");
    Check(Saved.find("exclude=true")!=std::string::npos,"color saving discarded the IHT exclusion");
    ColorPickerOpenPage.store(1);UpdateNoteColorPicker(&frame);const auto beforeEsc=Pages[0].color;
    MSG escape{};escape.hwnd=reinterpret_cast<HWND>(1);escape.message=WM_KEYDOWN;escape.wParam=VK_ESCAPE;
    Check(HandleNoteBridgeMessage(escape,{}) && escape.message==WM_NULL && ColorPickerAction.load()==1,
        "Escape did not cancel the color picker before game pause handling");
    UpdateNoteColorPicker(&frame);Check(!Picker.open && Pages[0].color==beforeEsc,"Escape applied an uncommitted picker draft");
    ColorPickerOpenPage.store(1);UpdateNoteColorPicker(&frame);QueuePickerCommand(0,0,4);CurrentPage=2;ColorPickerAction.store(2);UpdateNoteColorPicker(&frame);
    Check(!Picker.open && Pages[0].color==beforeEsc && Pages[1].color==NoteRgb{171,205,239},"page switch applied an old picker draft to either page");
    CurrentPage=1;ColorPickerOpenPage.store(1);UpdateNoteColorPicker(&frame);PickerFailWrite=true;Picker.dirty=true;UpdateNoteColorPicker(&frame);
    Check(!Picker.open,"failed picker label update left controls showing a stale color");PickerFailWrite=false;
    ColorPickerOpenPage.store(1);UpdateNoteColorPicker(&frame);RefuseWrite=true;QueuePickerCommand(0,0,5);ColorPickerAction.store(2);UpdateNoteColorPicker(&frame);
    Check(!Picker.open && ConfigDirty && Pages[0].color==NoteColorPresets[5],"failed color persistence lost the intended change or marked it saved");
    RefuseWrite=false;Check(FlushConfig() && !ConfigDirty,"failed color persistence did not retry");
    ColorPickerOpenPage.store(1);CloseNoteColorPicker();Check(!ColorPickerOpenPage.load(),"hidden stash retained a stale picker-open request");
    ColorPickerPanel=0;Context=nullptr;WidgetService=nullptr;PanelService=nullptr;OverlayService=nullptr;Active.store(false);
    ResetNativeNoteHandles();WriteConfigSnapshot=PersistConfig;
}
