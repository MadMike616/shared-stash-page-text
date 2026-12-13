#include "../src/plugin.cpp"
#include <iostream>

namespace {
int Checks{},Failures{},Sets{},Reads{},Writes{},Opens{},Closes{},Releases{},Bindings{},LiveHandles{},PeakHandles{};
bool RefuseRead{},RefuseWrite{},RefuseSet{},RefuseClose{},RefuseHide{},RefusePadding{},PanelOpen{},StaleRoot{},BackgroundEnabled{};
bool RefuseGeometry{},RefuseRect{};
bool NativeFocused{};
int Measures{},Resizes{};
NativeNoteLine TestLine{2.0F/3.0F,31};
std::array<D2RL::Widgets::Rect,1040> Rects;
std::array<std::string,1001> Inputs;
std::array<bool,1001> Visible,Enabled;
std::array<bool,1040> Held;
std::string Saved;
StashState State;
void Check(bool ok,const char* message) { ++Checks;if (!ok) { ++Failures;std::cerr<<message<<'\n'; } }
void Acquire(std::size_t h) { if (!Held[h]) { Held[h]=true;++LiveHandles;PeakHandles=std::max(PeakHandles,LiveHandles); } }
bool OnlyInput(std::size_t index) {
    for (std::size_t i=0;i<NoteStyles.size();++i)
        if (Visible[i]!=(i==index) || Enabled[i]!=(i==index)) return false;
    return !BackgroundEnabled;
}
StashState FakeState() noexcept { return State; }
bool Store() noexcept { ++Writes;if (RefuseWrite) return false;Saved=SerializeConfig();return true; }
void Message(const char* command) {
    D2RL::SharedEvents::UiMessageEvent event{.structSize=D2RL::SharedEvents::UiMessageEventSize,
        .target=PluginId,.command=command};
    (void)OnUiMessage(Context,&event,nullptr);
}
}
#include "native-padding-tests.inc"
#include "line-height-tests.inc"
#include "character-bridge-tests.inc"
#include "color-picker-tests.inc"
int main(int argc,char**) {
    const std::string fixture="page_count=3\nwindow_x=604\nwindow_y=20\nwindow_width=226\nwindow_height=38\nanchor_x=0\nanchor_y=0\nfont_size=23\nuser_extension=42\n[pages.1]\ntext=\"Runes\"\ncolor=\"#123456\"\n[pages.2]\ntext=\"Gems\"\ncolor=\"#ABCDEF\"\n[pages.3]\ntext=\"Third\"\ncolor=\"#123456\"\n[iht]\nexclude=true\n[foreign]\nkeep=7\n";
    Check(ParseConfig(fixture),"fixture config rejected");
    CheckNativePaddingOwnership();
    CheckNoteLineGeometry();
    PrepareNoteInput=[](const char*) noexcept { return !RefusePadding; };
    const auto layout=BuildLayout();
    if (argc>1) { std::cout<<(argc>2?BuildNoteColorPickerLayout():layout);return 0; }
    Check(NoteStyles.size()==3 && NoteStyles.back().custom,"RGB styles lost their reusable custom-color input");
    Check(layout.find("InputTextBoxWidget")!=std::string::npos && layout.find("\"fontStyle\":{\"pointSize\":28")!=std::string::npos,
        "native input did not restore the legacy physical text size");
    Check(layout.find("\"h\":\"center\",\"v\":\"center\"")!=std::string::npos,"native input alignment changed");
    Check(layout.find("\"padding\":{\"left\":0,\"top\":0,\"right\":0,\"bottom\":0}")!=std::string::npos,
        "inherited input margins leave less than a line for native character insertion");
    Check(layout.find("\"lineWrap\":true")!=std::string::npos && layout.find("\"canInsertNewlines\":false")!=std::string::npos,
        "native input collapsed the centered draw area to text width or accepted Return as a newline");
    Check(SerializeConfig().find("font_size = 23")!=std::string::npos,"native point conversion changed the saved font size");
    Check(SerializeConfig().find("user_extension=42")!=std::string::npos && SerializeConfig().find("[foreign]\nkeep=7")!=std::string::npos,
        "unowned config metadata lost");
    Check(SerializeConfig().find("exclude=true")!=std::string::npos,"IHT exclusion lost");
    const auto native=NativeNoteLayoutRect();
    for (auto [width,height] : {std::pair{1920,1080},{2560,1440},{3840,2160},{5120,1440}}) {
        const double scale=static_cast<double>(height)/NativeLayoutHeight;
        Check(std::abs(native.x*scale-Placement.x*static_cast<double>(height)/VirtualLayoutHeight)<=1.0,"native input field moved horizontally");
        Check(std::abs(native.y*scale-Placement.y*static_cast<double>(height)/VirtualLayoutHeight)<=1.0,"native input field moved vertically");
        Check(std::abs(NativeLayoutCoordinate(FontSize)*scale-FontSize*static_cast<double>(height)/VirtualLayoutHeight)<=1.0,
            "native input point size differs from the legacy physical size");
    }
    D2RL::PluginContext context{};Context=&context;WriteConfigSnapshot=Store;
    D2RL::WidgetService widgets{};
    widgets.findPanel=[](const D2RL::PluginContext*,const char*,D2RL::Widgets::WidgetHandle* h) noexcept { *h=1;Acquire(*h);return D2RL::Widgets::Result::Success; };
    widgets.findWidget=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle,const char* name,D2RL::Widgets::WidgetHandle* h) noexcept {
        const auto found=std::find_if(NoteStyles.begin(),NoteStyles.end(),[&](const auto& style){return style.name==name;});
        *h=std::strcmp(name,"NoteBackground")==0?2:10+static_cast<std::size_t>(found-NoteStyles.begin());Acquire(*h);return D2RL::Widgets::Result::Success;
    };
    widgets.getWidgetState=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle h,D2RL::Widgets::State* state) noexcept {
        if (StaleRoot) { StaleRoot=false;return D2RL::Widgets::Result::StaleHandle; }
        *state={};if (h>=10) *state={Visible[h-10],Enabled[h-10],NativeFocused};
        return D2RL::Widgets::Result::Success;
    };
    widgets.getWidgetScreenRect=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle,D2RL::Widgets::ScreenRect* rect) noexcept {
        *rect={100,50,180,32};return D2RL::Widgets::Result::Success;
    };
    EnsureNoteBridgeHook=[]() noexcept { return true; };
    widgets.setWidgetRect=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle h,const D2RL::Widgets::Rect* rect) noexcept {
        ++Resizes;if (RefuseRect) return D2RL::Widgets::Result::Busy;
        Rects[h]=*rect;return D2RL::Widgets::Result::Success;
    };
    ReadNoteLine=[](const char*,NativeNoteLine& line) noexcept { ++Measures;line=TestLine;return !RefuseGeometry; };
    widgets.setWidgetEventMessage=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle,D2RL::Widgets::EventKind,const char*,const char*) noexcept {
        ++Bindings;return D2RL::Widgets::Result::Success;
    };
    widgets.setWidgetEnabled=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle h,bool value) noexcept {
        if (h==2) BackgroundEnabled=value;else Enabled[h-10]=value;
        return D2RL::Widgets::Result::Success;
    };
    widgets.setWidgetVisible=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle h,bool value) noexcept {
        if (!value && RefuseHide) return D2RL::Widgets::Result::Busy;
        Visible[h-10]=value;return D2RL::Widgets::Result::Success;
    };
    widgets.setInputText=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle h,const char* value) noexcept {
        if (RefuseSet) return D2RL::Widgets::Result::Busy;
        ++Sets;Inputs[h-10]=value;Message("Edit");return D2RL::Widgets::Result::Success;
    };
    widgets.getInputText=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle h,char* out,std::uint32_t size,std::uint32_t* needed) noexcept {
        ++Reads;if (RefuseRead) return D2RL::Widgets::Result::Busy;
        const auto& text=Inputs[h-10];*needed=static_cast<std::uint32_t>(text.size()+1);
        if (text.size()+1>size) return D2RL::Widgets::Result::BufferTooSmall;
        std::memcpy(out,text.c_str(),text.size()+1);return D2RL::Widgets::Result::Success;
    };
    widgets.releaseHandle=[](const D2RL::PluginContext*,D2RL::Widgets::WidgetHandle h) noexcept {
        ++Releases;if (Held[h]) { Held[h]=false;--LiveHandles; }return D2RL::Widgets::Result::Success;
    };
    WidgetService=&widgets;
    D2RL::PanelService panels{};
    panels.getPanelInfo=[](const D2RL::PluginContext*,D2RL::Panels::RegistrationHandle,D2RL::Panels::PanelInfo* out) noexcept {
        out->presentationState=PanelOpen?D2RL::Panels::PresentationState::Open:D2RL::Panels::PresentationState::Closed;return D2RL::Panels::Result::Success;
    };
    panels.openPanel=[](const D2RL::PluginContext*,D2RL::Panels::RegistrationHandle) noexcept {
        // Match the live 1.4.1 capture: native open shows/enables every descendant.
        Visible.fill(true);Enabled.fill(true);BackgroundEnabled=true;
        PanelOpen=true;++Opens;return D2RL::Panels::Result::Success;
    };
    panels.closePanel=[](const D2RL::PluginContext*,D2RL::Panels::RegistrationHandle) noexcept {
        if (RefuseClose) return D2RL::Panels::Result::Busy;
        PanelOpen=false;NativeFocused=false;++Closes;return D2RL::Panels::Result::Success;
    };
    panels.unregisterPanel=[](const D2RL::PluginContext*,D2RL::Panels::RegistrationHandle) noexcept { return D2RL::Panels::Result::Success; };
    PanelService=&panels;PanelHandle=1;StashStateReader=FakeState;Active.store(true);
    D2RL::Overlay::Frame frame{.structSize=D2RL::Overlay::FrameSize,.screenWidth=2560,.screenHeight=1440};
    auto tick=[&]{OnNoteFrame(&context,&frame,nullptr);};
    tick();Check(!PageNoteRenderEnabled.load() && Sets==0,"closed stash bound an input");
    State={true,true,1};tick();
    Check(EditorPage==1 && CurrentPage==1 && Inputs[0]=="Runes" && Visible[0],"first Shared note did not load");
    Check(OnlyInput(0),"overlapping color inputs or background can intercept clicks after first open");
    Check(Reads==0 && Bindings==2 && Pages[0].text=="Runes","programmatic loading recursively saved or reassigned text");
    CheckNoteCharacterBridge();
    Inputs[0]="Dump";Message("Edit");
    Check(Pages[0].text=="Dump" && Saved.find("text = \"Dump\"")!=std::string::npos,"native input edit was not saved");
    auto sets=Sets;tick();
    Check(Sets==sets,"unchanged UI polling reset the native caret");
    Inputs[0]="DuXmp";Message("Edit");tick();
    Check(Sets==sets && Pages[0].text=="DuXmp","editing in the middle reset the caret or rewrote native text");
    State.page=2;tick();
    Check(EditorPage==2 && Inputs[1]=="Gems" && Visible[1] && !Visible[0],"page/color switch kept the wrong input visible");
    Check(OnlyInput(1),"previous color remained an enabled input target");
    Check(Pages[0].text=="DuXmp","page switch reassigned the old edit to a new page");
    Message("Edit");Check(Pages[0].text=="DuXmp" && Pages[1].text=="Gems","late native update corrupted another page");
    State.page=3;tick();
    Check(EditorPage==3 && Inputs[0]=="Third" && Pages[0].text=="DuXmp","shared-color input did not rebind to its own page");
    sets=Sets;State.open=false;tick();State.open=true;tick();
    Check(OnlyInput(0) && Sets==sets,"reopening the stash unmasked overlapping inputs or reset native text/caret");
    RefuseHide=true;State.open=false;tick();State.open=true;tick();
    Check(!PanelOpen && !PageNoteRenderEnabled.load(),"visibility-mask failure left overlapping inputs exposed");
    RefuseHide=false;tick();Check(OnlyInput(0) && PanelOpen,"visibility-mask failure did not recover");
    RefusePadding=true;State.open=false;tick();State.open=true;tick();
    Check(!PanelOpen && !PageNoteRenderEnabled.load(),"padding validation failure exposed an unusable input");
    RefusePadding=false;tick();Check(OnlyInput(0) && PanelOpen,"padding validation failure did not recover");
    Check(Rects[1].height==48 && Rects[2].height==48 && Rects[10].height==48,
        "live layout fit did not size the background, input and root together");
    const int measures=Measures,resizes=Resizes;tick();
    Check(Measures==measures && Resizes==resizes,"unchanged frames remeasured/resized the input and could disturb its caret");
    const auto setsBeforeResize=Sets;
    TestLine={0.5F,24};frame.screenWidth=1920;frame.screenHeight=1080;tick();
    Check(Measures==measures+1 && Rects[10].height==50 && !NoteGeometryDirty,
        "live resolution change did not request new native metrics and fit the input");
    Check(Rects[1].y*2+Rects[1].height==NativeNoteLayoutRect().y*2+NativeNoteLayoutRect().height
        && Sets==setsBeforeResize,"resolution fitting moved the field center or reset its text/caret");
    TestLine={1.0F,47};frame.screenWidth=3840;frame.screenHeight=2160;tick();
    Check(Rects[10].height==48 && Sets==setsBeforeResize,"4K change retained another resolution's line-height fit");
    TestLine={2.0F/3.0F,31};frame.screenWidth=5120;frame.screenHeight=1440;tick();
    Check(Rects[10].height==48 && Sets==setsBeforeResize,"ultrawide resolution change reset the input text");
    RefuseGeometry=true;NoteGeometryDirty=true;tick();
    Check(!PanelOpen && !PageNoteRenderEnabled.load(),"failed font measurement left an unusable input open");
    RefuseGeometry=false;tick();Check(PanelOpen && !NoteGeometryDirty,"font measurement failure did not retry");
    RefuseRect=true;NoteGeometryDirty=true;tick();
    Check(!PanelOpen && !PageNoteRenderEnabled.load(),"failed input resize was treated as successful");
    RefuseRect=false;tick();Check(PanelOpen && !NoteGeometryDirty,"failed input resize did not recover");
    RefuseRead=true;State.page=1;tick();
    Check(EditorPage==3 && CurrentPage==3,"failed save advanced to another page");
    Check(!PanelOpen && !PageNoteRenderEnabled.load(),"failed read left an old note visible against the newly selected stash page");
    RefuseRead=false;tick();Check(EditorPage==1 && Inputs[0]=="DuXmp","failed native read did not recover");
    RefuseWrite=true;Inputs[0]="Retry save";Message("Edit");
    Check(ConfigDirty && Pages[0].text=="Retry save","failed persistence discarded the edit or marked it saved");
    RefuseWrite=false;tick();
    Check(!ConfigDirty && Saved.find("Retry save")!=std::string::npos,"unchanged text did not retry failed persistence");
    const auto beforeClose=Closes,beforeOpen=Opens;Message("Commit");tick();
    Check(Closes==beforeClose+1 && Opens==beforeOpen+1 && EditorPage==1 && Inputs[0]=="Retry save","Return did not commit and cycle input focus safely");
    RefuseClose=true;Message("Commit");tick();
    Check(CommitPending.load() && !PageNoteRenderEnabled.load() && EditorPage==1,"busy Return handling discarded the pending commit or its page binding");
    RefuseClose=false;tick();
    Check(!CommitPending.load() && PanelOpen && Inputs[0]=="Retry save","busy Return handling did not recover");
    State={true,false,0};tick();Check(!PanelOpen && !PageNoteRenderEnabled.load(),"personal stash retained the Shared editor");
    State={true,true,0};tick();Check(!PageNoteRenderEnabled.load(),"unknown page displayed an unrelated note");
    State={true,true,1};tick();
    Inputs[0]=std::string(300,'A');Message("Edit");
    Check(Pages[0].text.size()==MaximumNoteBytes && Inputs[0].size()==MaximumNoteBytes,"ASCII byte limit did not match native input");
    std::string unicode;for (int i=0;i<100;++i) unicode+="\xF0\x9F\x98\x80";
    Inputs[0]=unicode;Message("Edit");
    Check(Pages[0].text.size()==256 && Inputs[0].size()==256 && Pages[0].text.back()=='\x80',"UTF-8 clipping split a code point");
    Check(LimitNoteUtf8(std::string(255,'B')+"\xC3\xA9").size()==255,"two-byte UTF-8 clipping split a code point");
    Check(LimitNoteUtf8(std::string(254,'B')+"\xE2\x82\xAC").size()==254,"three-byte UTF-8 clipping split a code point");
    Check(LimitNoteUtf8(std::string(252,'B')+"\xF0\x9F\x98\x80").size()==256,"exact UTF-8 boundary was truncated");
    Inputs[0]="After reload";Message("Edit");StaleRoot=true;tick();
    Check(EditorPage==1 && LastNativeNoteText=="After reload" && Releases>0,"stale layout did not restore its saved input binding");
    RefuseSet=true;State.page=2;tick();
    Check(EditorPage==1 && Pages[0].text=="After reload","failed native setter changed editor-page ownership");
    RefuseSet=false;tick();Check(EditorPage==2 && Inputs[1]=="Gems","failed native setter did not retry");
    Check(Saved.find("exclude=true")!=std::string::npos && Saved.find("[foreign]\nkeep=7")!=std::string::npos,"live editing lost unowned metadata");
    Shutdown();Check(!Active.load() && !EditorPage && NoteRoot==0,"native UI cleanup retained editor associations");
    Check(ParseConfig(Saved) && Pages[0].text=="After reload" && Pages[1].text=="Gems","restart roundtrip lost notes");
    auto included=Saved;const auto exclusion=included.find("exclude=true");
    Check(exclusion!=std::string::npos && ParseConfig(included.replace(exclusion,12,"exclude=false"))
        && SerializeConfig().find("exclude=false")!=std::string::npos,"IHT false exclusion was not preserved");
    ConfiguredPageCount=1000;
    for (std::size_t i=0;i<ConfiguredPageCount;++i) Pages[i].color={static_cast<std::uint8_t>(i>>8),static_cast<std::uint8_t>(i),0};
    (void)BuildLayout();Check(NoteStyles.size()==1001 && NoteStyles.back().custom,"maximum distinct-color page set or custom input was truncated");
    WidgetService=&widgets;PanelService=&panels;PanelHandle=1;Active.store(true);
    State={true,true,1};PanelOpen=false;Held.fill(false);LiveHandles=PeakHandles=0;
    tick();
    Check(OnlyInput(0),"1,000-color layout retained overlapping input targets");
    Check(PeakHandles<=3 && LiveHandles==2,"visibility masking retained one SDK handle per color");
    Shutdown();Check(LiveHandles==0,"native input handles leaked on shutdown");
    Context=nullptr;WriteConfigSnapshot=PersistConfig;
    CheckNotePickerFeature();
    std::cout<<Checks<<" checks; "<<Failures<<" failures\n";
    return Failures?1:0;
}
