#include <D2RLPlugin/api.h>
#include <D2RLPlugin/logging.h>

#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr std::size_t MaximumPageCount = 1000;
constexpr std::size_t DefaultPageCount = 3;
constexpr std::size_t MaximumNoteBytes = 256;
constexpr std::size_t MaximumConfigBytes = 1024 * 1024;
constexpr char DefaultFontFamily[] = "exocetblizzardot-medium";
constexpr int DefaultFontSize = 23;
constexpr char PluginId[] = "shared-stash-page-text";
constexpr char PanelLocalId[] = "Notes";
constexpr char LayoutResourcePath[] =
    "data/global/ui/layouts/shared-stash-page-text/Noteshd.json";

constexpr std::uintptr_t FindStockPanelRva = 0x846190;
constexpr std::uintptr_t GetBankTabRva = 0x23AF50;
constexpr std::uintptr_t GetPreviousSeasonRva = 0x23B910;
constexpr int BankPanelId = 24;
constexpr std::size_t WidgetVisibleOffset = 0x51;
constexpr std::size_t SharedPageOffset = 0x168;
constexpr std::size_t PreviousSeasonPageOffset = 0x170;

struct StashState {
    bool open{};
    bool shared{};
    std::size_t page{};
};

#include "shared_stash_default_config.hpp"

struct PageNote {
    std::string text;
    std::array<std::uint8_t, 3> color{255, 210, 127};
};

struct WindowPlacement {
    int x{605};
    int y{508};
    int width{420};
    int height{48};
    double anchorX{0.0};
    double anchorY{0.397};
};

std::string FontFamily{DefaultFontFamily};
int FontSize{DefaultFontSize};

constexpr D2RL::PluginInfo Info{
    .infoSize = D2RL::PluginInfoSize,
    .abiVersion = D2RL_PLUGIN_ABI_VERSION,
    .id = PluginId,
    .name = "Shared Stash Page Text",
    .version = "1.2.1",
    .author = "MadMike",
    .description = "Editable colored notes for Shared stash pages.",
    .flags = D2RL::PluginFlags::Client | D2RL::PluginFlags::NativeHooks,
};

const D2RL::PluginContext* Context{};
const D2RL::OverlayService* OverlayService{};
const D2RL::WidgetService* WidgetService{};
const D2RL::ResourceService* ResourceService{};
const D2RL::PanelService* PanelService{};
const D2RL::SharedEventService* EventService{};
const D2RL::LifecycleService* LifecycleService{};
D2RL::Overlay::CallbackHandle FrameHandle{};
D2RL::Resources::RegistrationHandle LayoutHandle{};
D2RL::Panels::RegistrationHandle PanelHandle{};
D2RL::SharedEvents::ListenerHandle MessageHandle{};
D2RL::Lifecycle::ListenerHandle GameJoinedHandle{};
std::array<PageNote, MaximumPageCount> Pages{};
std::mutex RenderSnapshotMutex;
WindowPlacement Placement{};
std::size_t ConfiguredPageCount{DefaultPageCount};
std::string LayoutJson;
struct NativeNoteStyle {
    std::array<std::uint8_t, 3> color;
    std::string name;
    D2RL::Widgets::WidgetHandle handle{};
    int appliedHeight{};
    bool custom{};
};
std::vector<NativeNoteStyle> NoteStyles;
D2RL::Widgets::WidgetHandle NoteRoot{};
std::size_t VisibleNoteStyle{MaximumPageCount};
std::string LastNativeNoteText;
std::size_t CurrentPage{1}, EditorPage{};
bool SharedTabSelected{}, StashOpen{}, IgnoreEditorChanges{}, NoteVisibilityDirty{true};
bool NoteGeometryDirty{true};
float LastNoteScreenWidth{},LastNoteScreenHeight{};
std::atomic_bool NewGamePending{}, SyncPending{}, Active{}, PageNoteRenderEnabled{}, CommitPending{};
std::string PreservedRootConfig, PreservedConfigSections, LastWrittenConfig;
constexpr int VirtualLayoutHeight=1801, NativeLayoutHeight=2160;
int NativeLayoutCoordinate(int value) noexcept {
    return static_cast<int>(std::lround(static_cast<double>(value)*NativeLayoutHeight/VirtualLayoutHeight));
}
D2RL::Widgets::Rect NativeNoteLayoutRect() noexcept {
    return {NativeLayoutCoordinate(Placement.x),NativeLayoutCoordinate(Placement.y),
        NativeLayoutCoordinate(Placement.width),NativeLayoutCoordinate(Placement.height)};
}
void ScheduleSync() noexcept;
void InvalidateNoteBridge() noexcept;

auto Trim(std::string_view value) -> std::string_view {
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front()))) {
        value.remove_prefix(1);
    }
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) {
        value.remove_suffix(1);
    }
    return value;
}

auto ParseQuoted(std::string_view value, std::string& output) -> bool {
    value = Trim(value);
    if (value.size() < 2 || value.front() != '"' || value.back() != '"') return false;
    output.clear();
    for (std::size_t i = 1; i + 1 < value.size(); ++i) {
        char character = value[i];
        if (character == '\\') {
            if (++i + 1 > value.size()) return false;
            switch (value[i]) {
            case '"': character = '"'; break;
            case '\\': character = '\\'; break;
            case 'n': character = ' '; break;
            case 'r': character = ' '; break;
            case 't': character = ' '; break;
            default: return false;
            }
        }
        if (static_cast<unsigned char>(character) < 0x20 || character == 0x7f) continue;
        output.push_back(character);
    }
    return output.size() <= MaximumNoteBytes;
}

auto Utf8ToWide(std::string_view text) -> std::wstring;

auto ParseFontFamily(std::string_view value, std::string& output) -> bool {
    std::string parsed;
    if (!ParseQuoted(value, parsed) || Trim(parsed).empty()) return false;
    const std::wstring wide = Utf8ToWide(parsed);
    if (wide.empty() || wide.size() >= LF_FACESIZE) return false;
    output = std::move(parsed);
    return true;
}

auto ParseColor(std::string_view value, std::array<std::uint8_t, 3>& output) -> bool {
    std::string text;
    if (!ParseQuoted(value, text) || text.size() != 7 || text.front() != '#') return false;
    for (std::size_t channel = 0; channel < 3; ++channel) {
        unsigned int parsed{};
        const auto begin = text.data() + 1 + channel * 2;
        const auto result = std::from_chars(begin, begin + 2, parsed, 16);
        if (result.ec != std::errc{} || result.ptr != begin + 2 || parsed > 255) return false;
        output[channel] = static_cast<std::uint8_t>(parsed);
    }
    return true;
}

auto ParseInteger(std::string_view value, int& output, int minimum, int maximum) -> bool {
    value = Trim(value);
    int parsedValue{};
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), parsedValue);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()
            || parsedValue < minimum || parsedValue > maximum) return false;
    output = parsedValue;
    return true;
}

auto ParseAnchor(std::string_view value, double& output) -> bool {
    value = Trim(value);
    double parsedValue{};
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(),
        parsedValue, std::chars_format::general);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()
            || !std::isfinite(parsedValue) || parsedValue < 0.0 || parsedValue > 1.0) return false;
    output = parsedValue;
    return true;
}

void CapturePassthroughConfig(std::string_view config) {
    // Keep metadata and other sections verbatim when saving owned note fields.
    PreservedRootConfig.clear();
    PreservedConfigSections.clear();
    bool rootSection = true, preserveSection = false, hasIht = false;
    for (std::size_t offset = 0; offset < config.size();) {
        const auto end = config.find('\n', offset);
        const auto next = end == config.npos ? config.size() : end + 1;
        const auto original = config.substr(offset, next - offset);
        const auto line = Trim(original);
        const auto header = Trim(line.substr(0, line.find('#')));
        if (!header.empty() && header.front() == '[') {
            rootSection = false;
            preserveSection = !header.starts_with("[pages.");
            hasIht = hasIht || header == "[iht]";
        }
        if (preserveSection) PreservedConfigSections.append(original);
        else if (rootSection && !line.empty() && line.front() != '#') {
            const auto equals = line.find('=');
            const auto key = Trim(line.substr(0, equals));
            constexpr std::array owned{"config_version", "page_count", "current_page", "shared_tab_selected",
                "window_x", "window_y", "window_width", "window_height", "font", "font_size", "anchor_x", "anchor_y"};
            if (std::none_of(owned.begin(), owned.end(), [&](const auto name) { return key == name; }))
                PreservedRootConfig.append(original);
        }
        offset = next;
    }
    if (!hasIht) PreservedConfigSections += "\n[iht]\nexclude = false\n";
}

auto ParseConfig(std::string_view config) -> bool {
    LastWrittenConfig.clear();
    CapturePassthroughConfig(config);
    for (auto& page : Pages) page = PageNote{};
    Placement = WindowPlacement{};
    ConfiguredPageCount = DefaultPageCount;
    CurrentPage = 1;
    EditorPage = 1;
    FontFamily = DefaultFontFamily;
    FontSize = DefaultFontSize;
    SharedTabSelected = false;
    bool rootSection = true;
    std::size_t selectedPage{};
    std::size_t cursor{};
    while (cursor < config.size()) {
        const std::size_t end = config.find('\n', cursor);
        std::string_view line = Trim(config.substr(cursor,
            end == std::string_view::npos ? config.size() - cursor : end - cursor));
        cursor = end == std::string_view::npos ? config.size() : end + 1;
        if (line.empty() || line.front() == '#') continue;
        const auto header = Trim(line.substr(0, line.find('#')));
        if (!header.empty() && header.front() == '[' && header.back() == ']') {
            rootSection = false;
            constexpr std::string_view prefix{"[pages."};
            if (header.size() < prefix.size() + 2 || header.substr(0, prefix.size()) != prefix) {
                selectedPage = 0;
                continue;
            }
            std::string_view number = header.substr(prefix.size(), header.size() - prefix.size() - 1);
            const auto parsed = std::from_chars(number.data(), number.data() + number.size(), selectedPage);
            if (parsed.ec != std::errc{} || parsed.ptr != number.data() + number.size()
                    || selectedPage == 0 || selectedPage > MaximumPageCount) {
                selectedPage = 0;
            }
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos) continue;
        const std::string_view key = Trim(line.substr(0, equals));
        std::string_view value = Trim(line.substr(equals + 1));
        const std::size_t comment = value.find('#');
        if (comment != std::string_view::npos && (comment == 0 || std::isspace(static_cast<unsigned char>(value[comment - 1])))) {
            value = Trim(value.substr(0, comment));
        }
        if (selectedPage == 0) {
            if (!rootSection) continue;
            if (key == "page_count") {
                int pageCount = static_cast<int>(ConfiguredPageCount);
                if (ParseInteger(value, pageCount, 1, static_cast<int>(MaximumPageCount))) {
                    ConfiguredPageCount = static_cast<std::size_t>(pageCount);
                }
            } else if (key == "current_page") {
                int currentPage = static_cast<int>(CurrentPage);
                if (ParseInteger(value, currentPage, 1, static_cast<int>(MaximumPageCount))) {
                    CurrentPage = static_cast<std::size_t>(currentPage);
                }
            } else if (key == "shared_tab_selected") {
                if (value == "true") SharedTabSelected = true;
                else if (value == "false") SharedTabSelected = false;
            } else if (key == "window_x") (void)ParseInteger(value, Placement.x, -5000, 5000);
            else if (key == "window_y") (void)ParseInteger(value, Placement.y, -5000, 5000);
            else if (key == "window_width") (void)ParseInteger(value, Placement.width, 80, 1600);
            else if (key == "window_height") (void)ParseInteger(value, Placement.height, 24, 300);
            else if (key == "font") (void)ParseFontFamily(value, FontFamily);
            else if (key == "font_size") (void)ParseInteger(value, FontSize, 8, 96);
            else if (key == "anchor_x") (void)ParseAnchor(value, Placement.anchorX);
            else if (key == "anchor_y") (void)ParseAnchor(value, Placement.anchorY);
            continue;
        }
        auto& page = Pages[selectedPage - 1];
        if (key == "text") {
            (void)ParseQuoted(value, page.text);
        } else if (key == "color") {
            (void)ParseColor(value, page.color);
        }
    }
    CurrentPage = (std::clamp)(CurrentPage, std::size_t{1}, ConfiguredPageCount);
    return true;
}

auto AppendQuoted(std::string& output, std::string_view text) -> void {
    output.push_back('"');
    for (char character : text) {
        if (character == '"' || character == '\\') output.push_back('\\');
        if (character == '\n' || character == '\r' || character == '\t') {
            output.push_back(' ');
        } else if (static_cast<unsigned char>(character) >= 0x20 && character != 0x7f) {
            output.push_back(character);
        }
    }
    output.push_back('"');
}

auto ColorText(const std::array<std::uint8_t, 3>& color) -> std::string {
    char buffer[8]{};
    std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X",
        color[0], color[1], color[2]);
    return buffer;
}

auto SerializeConfig() -> std::string {
    std::string result;
    result.reserve(1200);
    result += "# Shared Stash Page Text\n";
    result += "# Set page_count to the Shared stash page count (1-1000).\n";
    result += "# window_x/window_y are offsets from the normalized anchor point.\n";
    result += "# window_width/window_height use D2R UI coordinates.\n";
    result += "# font_size uses D2R UI coordinates and scales with the game window (8-96).\n";
    result += "# font accepts a D2R fontFace/file name or a Windows font family name.\n";
    result += "config_version = 1\n";
    result += "page_count = " + std::to_string(ConfiguredPageCount) + "\n";
    result += "current_page = " + std::to_string(CurrentPage) + "\n";
    result += std::string("shared_tab_selected = ") + (SharedTabSelected ? "true\n\n" : "false\n\n");
    result += "window_x = " + std::to_string(Placement.x) + "\n";
    result += "window_y = " + std::to_string(Placement.y) + "\n";
    result += "window_width = " + std::to_string(Placement.width) + "\n";
    result += "window_height = " + std::to_string(Placement.height) + "\n";
    result += "font = ";
    AppendQuoted(result, FontFamily);
    result += "\n";
    result += "font_size = " + std::to_string(FontSize) + "\n";
    char anchor[64]{};
    const auto anchorXResult = std::to_chars(anchor, anchor + sizeof(anchor),
        Placement.anchorX, std::chars_format::fixed, 3);
    result += "anchor_x = ";
    result.append(anchor, anchorXResult.ptr);
    result += "\n";
    const auto anchorYResult = std::to_chars(anchor, anchor + sizeof(anchor),
        Placement.anchorY, std::chars_format::fixed, 3);
    result += "anchor_y = ";
    result.append(anchor, anchorYResult.ptr);
    result += "\n\n";
    result += "# Example colors\n";
    result += "# Ethereal Grey = #636363\n";
    result += "# Normal White = #F0F0F0\n";
    result += "# Magic Blue = #4169E1\n";
    result += "# Rare Yellow = #FFFF00\n";
    result += "# Set Green = #00FF00\n";
    result += "# Unique Gold = #A59263\n";
    result += "# Crafted Orange = #FFA500\n\n";
    result += PreservedRootConfig;
    if (!result.empty() && result.back() != '\n') result.push_back('\n');
    for (std::size_t index = 0; index < ConfiguredPageCount; ++index) {
        result += "[pages.";
        result += std::to_string(index + 1);
        result += "]\ntext = ";
        AppendQuoted(result, Pages[index].text);
        result += "\ncolor = ";
        AppendQuoted(result, ColorText(Pages[index].color));
        result += "\n\n";
    }
    result += PreservedConfigSections;
    return result;
}

auto ReadConfiguration() -> bool {
    if (Context == nullptr || !Context->EnsureConfig(DefaultConfig.c_str())) return false;
    std::vector<char> buffer(MaximumConfigBytes, '\0');
    std::uint32_t required{};
    if (!Context->ReadConfig(buffer.data(), static_cast<std::uint32_t>(buffer.size()), &required)) {
        Context->LogWarn("SharedStashPageText: could not read the TOML config.");
        return false;
    }
    const auto terminator = std::find(buffer.begin(), buffer.end(), '\0');
    const std::size_t length = static_cast<std::size_t>(terminator - buffer.begin());
    if (length == buffer.size() || (required != 0 && required > buffer.size())) return false;
    return ParseConfig(std::string_view(buffer.data(), length));
}

auto BuildLayout() -> std::string {
    // Native InputTextBoxWidgets keep the game's font, alignment and RGB colors.
    // Reuse a widget for pages with the same color rather than allocating one per page.
    NoteStyles.clear();
    for (std::size_t page = 0; page < ConfiguredPageCount; ++page) {
        const auto color = Pages[page].color;
        if (std::none_of(NoteStyles.begin(), NoteStyles.end(),
                [&color](const auto& style) { return style.color == color; })) {
            NoteStyles.push_back({color, "NoteText" + std::to_string(NoteStyles.size())});
        }
    }
    // One reusable input accepts colors selected at runtime; fixed styles
    // retain their existing fields and behavior.
    NoteStyles.push_back({.color={255,210,127},.name="NoteCustom",.custom=true});
    std::string json;
    json.reserve(512 + NoteStyles.size() * 450);
    // Stored coordinates and font size use the legacy 1801-high reference.
    // Convert both to native HD 2160-high units, retaining RGB styles.
    const auto native = NativeNoteLayoutRect();
    json = R"json({"type":"Panel","name":"shared-stash-page-text/Notes","fields":{"priority":9006,"anchor":{"x":)json";
    json += std::to_string(Placement.anchorX) + ",\"y\":" + std::to_string(Placement.anchorY);
    json += "},\"rect\":{\"x\":" + std::to_string(native.x);
    json += ",\"y\":" + std::to_string(native.y);
    json += ",\"width\":" + std::to_string(native.width);
    json += ",\"height\":" + std::to_string(native.height) + "}},\"children\":[";
    const std::string rect = "{\"x\":0,\"y\":0,\"width\":" + std::to_string(native.width)
        + ",\"height\":" + std::to_string(native.height) + "}";
    json += "{\"type\":\"RectangleWidget\",\"name\":\"NoteBackground\",\"fields\":{\"rect\":"
        + rect + ",\"color\":[0.018,0.016,0.014,0.94]}}";
    for (const auto& style : NoteStyles) {
        json += ",{\"type\":\"InputTextBoxWidget\",\"name\":";
        AppendQuoted(json, style.name);
        // The layout declares zero margins; native initialization also needs
        // the guarded post-open cache correction in notes_native_padding.inc.
        json += ",\"fields\":{\"visible\":false,\"rect\":" + rect + ",\"padding\":{\"left\":0,\"top\":0,\"right\":0,\"bottom\":0},\"text\":\"\",\"maxStringLength\":256,\"canInsertNewlines\":false,\"imeEnabled\":true,\"fontType\":\"12ptF\",\"backgroundColor\":\"$FontColorTransparent\",\"leftCursorPadding\":0,\"fontStyle\":{\"pointSize\":"
            + std::to_string(NativeLayoutCoordinate(FontSize)) + ",\"fontColor\":{\"r\":" + std::to_string(style.color[0])
            + ",\"g\":" + std::to_string(style.color[1]) + ",\"b\":" + std::to_string(style.color[2])
            + ",\"a\":255},\"alignment\":{\"h\":\"center\",\"v\":\"center\"},"
              // The native non-wrapping input narrows its draw rect to the text's
              // measured width, which defeats horizontal alignment. Keep the
              // field-width layout; canInsertNewlines still prevents Return
              // from inserting a line break.
              "\"options\":{\"lineWrap\":true},\"dropShadow\":\"$DefaultDropShadow\"";
        // Exocet is the stock UI default; retain supported explicit font aliases.
        if (FontFamily == "formal" || FontFamily == "Formal") json += ",\"fontFace\":\"Formal\"";
        else if (FontFamily == "blizzardglobal" || FontFamily == "BlizzardGlobal")
            json += ",\"fontFace\":\"BlizzardGlobal\"";
        json += "}}}";
    }
    json += "]}";
    return json;
}

auto PersistConfig() noexcept -> bool {
    if (Context == nullptr) return false;
    try {
        // Refresh unowned metadata so an IHT exclusion changed during play is
        // retained. Reuse the read buffer instead of allocating it per save.
        static thread_local std::vector<char> current(MaximumConfigBytes);
        std::uint32_t required{};
        if (!Context->ReadConfig(current.data(), static_cast<std::uint32_t>(current.size()), &required)
                || (required != 0 && required > current.size())) {
            Context->LogWarn("SharedStashPageText: could not preserve current TOML metadata; save will retry.");
            return false;
        }
        const auto end = std::find(current.begin(), current.end(), '\0');
        if (end == current.end()) return false;
        CapturePassthroughConfig(std::string_view(current.data(), static_cast<std::size_t>(end-current.begin())));
        const std::string text = SerializeConfig();
        if (text == LastWrittenConfig) return true;
        const bool written = Context->WriteConfig(text.c_str());
        if (written) LastWrittenConfig = text;
        if (!written) Context->LogWarn("SharedStashPageText: TOML write failed; config changes may not survive a restart.");
        return written;
    } catch (...) {
        Context->LogError("SharedStashPageText: config serialization failed.");
        return false;
    }
}

auto Utf8ToWide(std::string_view text) -> std::wstring {
    if (text.empty()) return {};
    const int sourceLength = static_cast<int>((std::min)(text.size(),
        static_cast<std::size_t>((std::numeric_limits<int>::max)())));
    const int required = MultiByteToWideChar(CP_UTF8, 0, text.data(), sourceLength, nullptr, 0);
    if (required <= 0) return {};
    std::wstring result(static_cast<std::size_t>(required), L'\0');
    const int written = MultiByteToWideChar(CP_UTF8, 0, text.data(), sourceLength,
        result.data(), required);
    if (written <= 0) return {};
    result.resize(static_cast<std::size_t>(written));
    return result;
}

#include "notes_native_padding.inc"
#include "notes_custom_color.inc"
#include "notes_line_height.inc"
#include "notes_input.inc"
#include "notes_character_bridge.inc"
#include "notes_color_picker.inc"

auto ReadNativeStashState() noexcept -> StashState {
    if (Context == nullptr || Context->exeBase == 0) return {};
    __try {
    using FindPanelFn = const std::byte*(__fastcall*)(int);
    using GetTabFn = std::uint8_t(__fastcall*)(const void*);
    using GetPreviousSeasonFn = std::uint8_t(__fastcall*)(const void*);
    const auto findPanel = reinterpret_cast<FindPanelFn>(Context->exeBase + FindStockPanelRva);
    const auto getTab = reinterpret_cast<GetTabFn>(Context->exeBase + GetBankTabRva);
    const auto getPreviousSeason = reinterpret_cast<GetPreviousSeasonFn>(Context->exeBase + GetPreviousSeasonRva);

    const std::byte* panel = findPanel(BankPanelId);
    if (panel == nullptr || panel[WidgetVisibleOffset] == std::byte{}) return {};
    StashState state{.open = true, .shared = getTab(panel) == 1};
    if (state.shared) {
        std::size_t zeroBasedPage{};
        const std::size_t offset = getPreviousSeason(panel)
            ? PreviousSeasonPageOffset : SharedPageOffset;
        std::memcpy(&zeroBasedPage, panel + offset, sizeof(zeroBasedPage));
        if (zeroBasedPage < MaximumPageCount) state.page = zeroBasedPage + 1;
    }
    return state;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return {}; }
}

auto (*StashStateReader)() noexcept -> StashState = ReadNativeStashState;

bool ValidateStashReader() noexcept {
    constexpr std::uint8_t panelEntry[]{0x48,0x83,0xEC,0x28,0x48,0x83,0x3D,0xD4,0x9F,0xBF,0x02,0x00};
    constexpr std::uint8_t tabEntry[]{0x48,0x89,0x5C,0x24,0x08,0x57,0x48,0x83,0xEC,0x20};
    constexpr std::uint8_t seasonEntry[]{0x40,0x57,0x48,0x83,0xEC,0x20,0x48,0x8D,0x15,0x7B,0x93,0xAA,0x01};
    constexpr std::uint8_t visibleField[]{0x80,0x79,0x51,0x00};
    constexpr std::uint8_t sharedField[]{0x48,0x8B,0x85,0x68,0x01,0x00,0x00};
    constexpr std::uint8_t seasonField[]{0x48,0x8B,0x85,0x70,0x01,0x00,0x00};
    return D2RL::CheckExpectedBytesOrCallThrough(Context, FindStockPanelRva, panelEntry, sizeof(panelEntry))
        && D2RL::CheckExpectedBytesOrCallThrough(Context, GetBankTabRva, tabEntry, sizeof(tabEntry))
        && D2RL::CheckExpectedBytesOrCallThrough(Context, GetPreviousSeasonRva, seasonEntry, sizeof(seasonEntry))
        && Context->CheckExpectedBytes(0x23A62B, visibleField, sizeof(visibleField))
        && Context->CheckExpectedBytes(0x23AEF9, sharedField, sizeof(sharedField))
        && Context->CheckExpectedBytes(0x23AE48, seasonField, sizeof(seasonField));
}


void SyncPanelUi(const D2RL::PluginContext*, void*) noexcept {
    SyncPending.store(false, std::memory_order_release);
    if (!Active.load(std::memory_order_acquire) || !Context || !PanelService || !PanelHandle) return;
    static std::uint32_t failedReads{};
    if (!SavePageInput()) {
        if (++failedReads == 120) Context->LogWarn("SharedStashPageText: input/config save is unavailable; page changes will retry.");
        PageNoteRenderEnabled.store(false, std::memory_order_release);
        (void)PanelService->closePanel(Context, PanelHandle);
        return;
    }
    failedReads = 0;
    if (CommitPending.exchange(false, std::memory_order_acq_rel)) {
        if (PanelService->closePanel(Context, PanelHandle) != D2RL::Panels::Result::Success) {
            CommitPending.store(true, std::memory_order_release);
            PageNoteRenderEnabled.store(false, std::memory_order_release);
            return;
        }
        ResetNativeNoteHandles();
    }
    const bool newGame = NewGamePending.exchange(false, std::memory_order_acq_rel);
    const StashState state = StashStateReader();
    const bool pageKnown = !state.shared || state.page != 0;
    const auto page = state.shared && pageKnown ? state.page : (newGame ? 1 : CurrentPage);
    const bool changed = newGame || StashOpen != state.open || SharedTabSelected != state.shared || CurrentPage != page;
    if (changed) {
        StashOpen = state.open;SharedTabSelected = state.shared;CurrentPage = page;
        ConfigDirty = true;(void)FlushConfig();
    }
    bool panelOpen{};
    D2RL::Panels::PanelInfo info{.structSize=D2RL::Panels::PanelInfoSize};
    if (PanelService->getPanelInfo(Context,PanelHandle,&info)==D2RL::Panels::Result::Success)
        panelOpen=info.presentationState==D2RL::Panels::PresentationState::Open;
    const bool shouldOpen=StashOpen && SharedTabSelected && pageKnown && CurrentPage>=1 && CurrentPage<=ConfiguredPageCount;
    if (shouldOpen && !panelOpen) {
        panelOpen=PanelService->openPanel(Context,PanelHandle)==D2RL::Panels::Result::Success;
        if (panelOpen) NoteVisibilityDirty=true;
    }
    else if (!shouldOpen && panelOpen) (void)PanelService->closePanel(Context,PanelHandle);
    PageNoteRenderEnabled.store(shouldOpen && panelOpen,std::memory_order_release);
}

void __cdecl OnNoteFrame(const D2RL::PluginContext* context,const D2RL::Overlay::Frame* frame,void*) noexcept {
    if (context!=Context || !frame || frame->structSize<D2RL::Overlay::FrameRequiredSize || !Active.load()) return;
    DrainNoteBridge();
    if (frame->screenWidth!=LastNoteScreenWidth || frame->screenHeight!=LastNoteScreenHeight) {
        LastNoteScreenWidth=frame->screenWidth;LastNoteScreenHeight=frame->screenHeight;
        NoteGeometryDirty=true;
    }
    SyncPanelUi(context,nullptr);
    if (!PageNoteRenderEnabled.load()) { CloseNoteColorPicker();InvalidateNoteBridge();return; }
    UpdateNoteColorPicker(frame);
    static std::uint32_t failedUpdates{};
    const auto& note=Pages[CurrentPage-1];
    if (!UpdateNativeNoteText(note.text,note.color)) {
        if (++failedUpdates==120) Context->LogWarn("SharedStashPageText: native input field is unavailable; binding will retry.");
        InvalidateNoteBridge();
        PageNoteRenderEnabled.store(false,std::memory_order_release);
        (void)PanelService->closePanel(Context,PanelHandle);
    } else { failedUpdates=0;RefreshNoteBridge();DrawNoteColorPicker(frame); }
}

void ScheduleSync() noexcept { SyncPending.store(true,std::memory_order_release); }

auto __cdecl OnUiMessage(const D2RL::PluginContext* context,const D2RL::SharedEvents::UiMessageEvent* event,void*) noexcept
        -> D2RL::SharedEvents::UiMessageAction {
    using D2RL::SharedEvents::UiMessageAction;
    if (context!=Context || !event || event->structSize<D2RL::SharedEvents::UiMessageEventRequiredSize
            || !event->target || !event->command || !Active.load()) return UiMessageAction::Continue;
    DrainNoteBridge();
    if (std::string_view(event->target)==PluginId) {
        const std::string_view command(event->command);
        if (command=="Edit" && !IgnoreEditorChanges) (void)SavePageInput();
        else if (command=="Commit") { (void)SavePageInput();CommitPending.store(true); }
        else if (command=="ColorApply") ColorPickerAction.store(2);
        else if (command=="ColorCancel") ColorPickerAction.store(1);
    }
    ScheduleSync();
    return UiMessageAction::Continue;
}

void __cdecl OnGameJoined(const D2RL::PluginContext* context,const D2RL::Lifecycle::GameplayEvent* event,void*) noexcept {
    if (context!=Context || !D2RL::Lifecycle::HasGameplayEventField(event,D2RL::Lifecycle::GameplayEventRequiredSize)
            || event->kind!=D2RL::Lifecycle::GameplayEventKind::GameJoined) return;
    NewGamePending.store(true,std::memory_order_release);ScheduleSync();
}

auto RegisterServices(const D2RL::PluginContext* context) -> bool {
    NoteBridgeStopping.store(false,std::memory_order_release);
    if (!ValidateStashReader()) { context->LogError("SharedStashPageText: stock stash state helpers/layout did not validate."); return false; }
    if (!ValidateNativeInputPadding()) { context->LogError("SharedStashPageText: native input padding layout did not validate."); return false; }
    if (!ValidateNativeNoteMeasurement()) { context->LogError("SharedStashPageText: native font measurement did not validate."); return false; }
    if (!ValidateNoteCharacterInsertion()) { context->LogError("SharedStashPageText: native character insertion did not validate."); return false; }
    if (!ValidateNativeNoteColor()) { context->LogError("SharedStashPageText: native note color fields did not validate."); return false; }
    if (context->QueryService(&OverlayService) != D2RL::ServiceQueryResult::Success
            || !D2RL::HasOverlayServiceField(OverlayService, D2RL::OverlayServiceRequiredSize)
            || !OverlayService->registerFrameCallback || !OverlayService->unregisterFrameCallback
            || !OverlayService->drawFilledRectangle
            ) return false;
    if (context->QueryService(&WidgetService) != D2RL::ServiceQueryResult::Success
            || !D2RL::HasWidgetServiceField(WidgetService, D2RL::WidgetServiceReleaseHandleFieldEnd)
            || !WidgetService->findPanel || !WidgetService->findWidget || !WidgetService->getInputText || !WidgetService->setInputText
            || !WidgetService->setWidgetVisible || !WidgetService->getWidgetState || !WidgetService->setWidgetEnabled
            || !WidgetService->setWidgetEventMessage
            || !WidgetService->setWidgetRect
            || !WidgetService->getWidgetScreenRect
            || !WidgetService->setText
            || !WidgetService->releaseHandle) return false;
    if (context->QueryService(&ResourceService)
            != D2RL::ServiceQueryResult::Success
            || ResourceService == nullptr || ResourceService->serviceSize < D2RL::ResourceServiceRequiredSize
            || ResourceService->registerResource == nullptr || ResourceService->unregisterResource == nullptr) return false;
    if (context->QueryService(&PanelService)
            != D2RL::ServiceQueryResult::Success
            || PanelService == nullptr || PanelService->serviceSize < D2RL::PanelServiceRequiredSize
            || PanelService->registerPanel == nullptr || PanelService->unregisterPanel == nullptr
            || PanelService->getPanelInfo == nullptr || PanelService->openPanel == nullptr
            || PanelService->closePanel == nullptr) return false;
    if (context->QueryService(&EventService)
            != D2RL::ServiceQueryResult::Success
            || EventService == nullptr || EventService->serviceSize < D2RL::SharedEventServiceRequiredSize
            || EventService->registerUiMessageListener == nullptr
            || EventService->unregisterUiMessageListener == nullptr) return false;
    if (context->QueryService(&LifecycleService)
            != D2RL::ServiceQueryResult::Success
            || LifecycleService == nullptr || LifecycleService->serviceSize < D2RL::LifecycleServiceRequiredSize
            || LifecycleService->registerGameplayEventListener == nullptr
            || LifecycleService->unregisterGameplayEventListener == nullptr) return false;
    return true;
}

auto InitializePlugin(const D2RL::PluginContext* context) -> bool {
    if (!ReadConfiguration()) return false;
    // Persist parsed settings at startup so the loader's config API writes the
    // complete TOML before editing begins, including on the first run.
    ConfigDirty = !PersistConfig();
    if (!RegisterServices(context)) return false;
    LayoutJson = BuildLayout();
    const D2RL::Resources::ResourceRegistration resource{
        .structSize = D2RL::Resources::ResourceRegistrationSize,
        .flags = 0,
        .path = LayoutResourcePath,
        .bytes = LayoutJson.data(),
        .byteCount = LayoutJson.size(),
    };
    if (ResourceService->registerResource(context, &resource, &LayoutHandle)
            != D2RL::Resources::Result::Success
            || LayoutHandle == D2RL::Resources::InvalidHandle) return false;
    const D2RL::Panels::PanelRegistration registration{
        .structSize = D2RL::Panels::PanelRegistrationSize,
        .flags = D2RL::Panels::PanelFlags::TextEntry,
        .localId = PanelLocalId,
    };
    if (PanelService->registerPanel(context, &registration, &PanelHandle)
            != D2RL::Panels::Result::Success
            || PanelHandle == D2RL::Panels::InvalidHandle) return false;
    if (!RegisterNoteColorPicker()) return false;
    const D2RL::SharedEvents::UiMessageListener listener{
        .structSize = D2RL::SharedEvents::UiMessageListenerSize,
        .flags = 0,
        .priority = 1000,
        .reserved = 0,
        .callback = OnUiMessage,
        .userData = nullptr,
    };
    if (EventService->registerUiMessageListener(context, &listener, &MessageHandle)
            != D2RL::SharedEvents::Result::Success
            || MessageHandle == D2RL::SharedEvents::InvalidHandle) return false;
    const D2RL::Lifecycle::GameplayEventListener gameJoinedListener{
        .structSize = D2RL::Lifecycle::GameplayEventListenerSize,
        .flags = 0,
        .kind = D2RL::Lifecycle::GameplayEventKind::GameJoined,
        .reserved = 0,
        .callback = OnGameJoined,
        .userData = nullptr,
    };
    if (LifecycleService->registerGameplayEventListener(context, &gameJoinedListener, &GameJoinedHandle)
            != D2RL::Lifecycle::Result::Success
            || GameJoinedHandle == D2RL::Lifecycle::InvalidHandle) return false;
    const D2RL::Overlay::CallbackRegistration callback{
        .structSize = D2RL::Overlay::CallbackRegistrationSize,
        .phase = D2RL::Overlay::Phase::AfterGameUi, .priority = 0, .callback = OnNoteFrame,
    };
    if (OverlayService->registerFrameCallback(context, &callback, &FrameHandle) != D2RL::Overlay::Result::Success
            || FrameHandle == D2RL::Overlay::InvalidCallbackHandle) return false;
    Context->LogInfo("SharedStashPageText: native game input field registered; text, caret and selection share one layout.");
    Active.store(true, std::memory_order_release);
    return true;
}

void Shutdown() noexcept {
    Active.store(false, std::memory_order_release);
    StopNoteBridge();
    UnregisterNoteColorPicker();
    PageNoteRenderEnabled.store(false, std::memory_order_release);
    if (Context && OverlayService && FrameHandle != D2RL::Overlay::InvalidCallbackHandle)
        (void)OverlayService->unregisterFrameCallback(Context, FrameHandle);
    FrameHandle = D2RL::Overlay::InvalidCallbackHandle;
    OverlayService = nullptr;
    SavePageInput();
    ResetNativeNoteHandles();
    WidgetService = nullptr;
    NoteStyles.clear();
    if (Context != nullptr && EventService != nullptr && MessageHandle != D2RL::SharedEvents::InvalidHandle) {
        (void)EventService->unregisterUiMessageListener(Context, MessageHandle);
    }
    if (Context != nullptr && LifecycleService != nullptr && GameJoinedHandle != D2RL::Lifecycle::InvalidHandle) {
        (void)LifecycleService->unregisterGameplayEventListener(Context, GameJoinedHandle);
    }
    if (Context != nullptr && PanelService != nullptr && PanelHandle != D2RL::Panels::InvalidHandle) {
        (void)PanelService->unregisterPanel(Context, PanelHandle);
    }
    if (Context != nullptr && ResourceService != nullptr && LayoutHandle != D2RL::Resources::InvalidHandle) {
        (void)ResourceService->unregisterResource(Context, LayoutHandle);
    }
    MessageHandle = D2RL::SharedEvents::InvalidHandle;
    GameJoinedHandle = D2RL::Lifecycle::InvalidHandle;
    PanelHandle = D2RL::Panels::InvalidHandle;
    LayoutHandle = D2RL::Resources::InvalidHandle;
    EventService = nullptr;
    LifecycleService = nullptr;
    PanelService = nullptr;
    ResourceService = nullptr;
    LayoutJson.clear();
    {
        std::lock_guard lock(RenderSnapshotMutex);
        SharedTabSelected = false;
        StashOpen = false;
        CurrentPage = 1;
    }
    NewGamePending.store(false, std::memory_order_release);
    SyncPending.store(false, std::memory_order_release);
    CommitPending.store(false, std::memory_order_release);
}

} // namespace

D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const D2RL::PluginInfo* {
    return &Info;
}

D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const D2RL::PluginContext* context) noexcept -> bool {
    Shutdown();
    if (!D2RL::HasContext(context) || context->abiVersion != D2RL_PLUGIN_ABI_VERSION) return false;
    Context = context;
    bool initialized{};
    try {
        initialized = InitializePlugin(context);
    } catch (...) {
        Context->LogError("SharedStashPageText: initialization failed while preparing config or layout data.");
    }
    if (!initialized) {
        Context->LogError("SharedStashPageText: could not initialize the stash note panel.");
        Shutdown();
        Context = nullptr;
        return false;
    }
    D2RL::LogInfoF(Context,"Shared Stash Page Text %s is ready with native text entry.",Info.version);
    return true;
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {
    Shutdown();
    Context = nullptr;
}
