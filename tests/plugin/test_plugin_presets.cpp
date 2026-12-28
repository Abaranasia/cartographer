#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <set>

#include "PluginEditor.h"
#include "PluginTestUtils.h"
#include "PresetManager.h"

using namespace plugintest;
namespace cp = cartographer::plugin;
using cp::PresetError;
using cp::PresetManager;

namespace {

// A scratch directory under the system temp folder, removed on destruction. Tests never touch the real user directory.
struct TempDir {
    juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                         .getChildFile("cartographer-preset-tests-" + juce::String::toHexString(juce::Random::getSystemRandom().nextInt64()))
                         .getChildFile("Presets");
    ~TempDir() { dir.getParentDirectory().deleteRecursively(); }
};

// Every parameter except the momentary Force Alignment (never part of a preset).
std::vector<std::string> presetIds()
{
    auto ids = allExpectedIds(cp::kNumPlanets);
    ids.erase(std::remove(ids.begin(), ids.end(), "force_alignment"), ids.end());
    return ids;
}

std::vector<float> snapshot(CartographerAudioProcessor& p)
{
    std::vector<float> v;
    for (const auto& id : presetIds()) v.push_back(raw(p, id));
    return v;
}

void scramble(CartographerAudioProcessor& p)
{
    setPlain(p, "root", 55.0f);
    setPlain(p, "scale_mode", 5.0f);
    setPlain(p, "drone_always_on", 0.0f);
    setPlain(p, "time_scale", 3.3f);
    setPlain(p, "master_volume", -12.5f);
    setPlain(p, "align_tolerance", 17.3f);
    setPlain(p, "seed", 4321.0f);
    setPlain(p, "gravity", 0.77f);
    setPlain(p, "belt_count", 19.0f);
    setPlain(p, "belt_size", 333.0f);
    setPlain(p, "belt_width", 0.11f);
    for (int i = 0; i < cp::kNumPlanets; ++i) {
        setPlain(p, planetId(i, "enable"), i % 2 == 0 ? 0.0f : 1.0f);
        setPlain(p, planetId(i, "radius"), 0.12f + 0.0713f * static_cast<float>(i));
        setPlain(p, planetId(i, "phase"), 0.1f + 0.1337f * static_cast<float>(i));
        setPlain(p, planetId(i, "ecc"), 0.05f + 0.13f * static_cast<float>(i));
        setPlain(p, planetId(i, "level"), 0.3f + 0.1f * static_cast<float>(i));
        setPlain(p, planetId(i, "moons"), static_cast<float>(i % 3));
    }
}

void writeFile(const juce::File& f, const juce::String& text)
{
    f.getParentDirectory().createDirectory();
    REQUIRE(f.replaceWithText(text));
}

juce::String validPresetXml(int schemaVersion, const juce::String& paramValue = "50")
{
    return "<CartographerState schemaVersion=\"" + juce::String(schemaVersion) + "\"><PARAM id=\"root\" value=\"" + paramValue + "\"/></CartographerState>";
}
} // namespace

TEST_CASE("Factory presets: count, unique names, Init first, all values within range", "[plugin][presets]")
{
    CartographerAudioProcessor p;
    const int n = PresetManager::numFactoryPresets();
    CHECK(n >= 6);
    CHECK(n <= 10);
    CHECK(PresetManager::factoryPresetName(0) == "Init");
    std::set<juce::String> names;
    for (int i = 0; i < n; ++i) {
        INFO("factory preset " << i);
        const auto name = PresetManager::factoryPresetName(i);
        CHECK(name.isNotEmpty());
        CHECK(PresetManager::sanitizeName(name) == name); // factory names are valid file names too
        names.insert(name.toLowerCase());

        const auto values = PresetManager::factoryPresetValues(i);
        CHECK(values.size() == presetIds().size());
        for (const auto& [id, plain] : values) {
            INFO(id);
            auto& rp = param(p, id);
            const auto range = rp.getNormalisableRange();
            CHECK(std::isfinite(plain));
            CHECK(plain >= range.start);
            CHECK(plain <= range.end);
        }
    }
    CHECK(static_cast<int>(names.size()) == n);
}

TEST_CASE("Every factory preset loads and sets its parameters", "[plugin][presets]")
{
    TempDir tmp;
    CartographerAudioProcessor p;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    for (int i = 0; i < PresetManager::numFactoryPresets(); ++i) {
        scramble(p);
        const auto res = mgr.loadFactory(i);
        INFO(PresetManager::factoryPresetName(i));
        REQUIRE(res.ok());
        CHECK(mgr.currentPresetName() == PresetManager::factoryPresetName(i));
        CHECK_FALSE(mgr.isModified());
        for (const auto& [id, plain] : PresetManager::factoryPresetValues(i)) {
            INFO(id);
            CHECK(raw(p, id) == Catch::Approx(plain).margin(1e-4));
        }
    }
    CHECK_FALSE(mgr.loadFactory(-1).ok());
    CHECK_FALSE(mgr.loadFactory(PresetManager::numFactoryPresets()).ok());
}

TEST_CASE("Init preset equals the parameter defaults", "[plugin][presets]")
{
    TempDir tmp;
    CartographerAudioProcessor p, defaults;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    scramble(p);
    REQUIRE(snapshot(p) != snapshot(defaults));
    REQUIRE(mgr.loadFactory(0).ok());
    // Element-wise with a tiny margin: the default of an int parameter such as belt_count comes out of JUCE as 7.9999995.
    const auto loaded = snapshot(p), wanted = snapshot(defaults);
    REQUIRE(loaded.size() == wanted.size());
    for (std::size_t i = 0; i < loaded.size(); ++i) {
        INFO("parameter " << presetIds()[i]);
        CHECK(loaded[i] == Catch::Approx(wanted[i]).margin(1e-4));
    }
    // The table itself also matches the defaults.
    for (const auto& [id, plain] : PresetManager::factoryPresetValues(0)) {
        INFO(id);
        CHECK(plain == Catch::Approx(raw(defaults, id)).margin(1e-4));
    }
}

TEST_CASE("Factory presets keep comets off at the default level", "[plugin][presets][comet]")
{
    for (int i = 0; i < PresetManager::numFactoryPresets(); ++i) {
        INFO(PresetManager::factoryPresetName(i));
        bool sawRate = false, sawLevel = false;
        for (const auto& [id, plain] : PresetManager::factoryPresetValues(i)) {
            if (id == "comet_rate") {
                sawRate = true;
                CHECK(plain == 0.0f);
            }
            if (id == "comet_level") {
                sawLevel = true;
                CHECK(plain == Catch::Approx(0.6f));
            }
        }
        CHECK(sawRate);
        CHECK(sawLevel);
    }
}

TEST_CASE("Loading a preset never latches the momentary Force Alignment parameter", "[plugin][presets]")
{
    TempDir tmp;
    CartographerAudioProcessor p;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    setPlain(p, "force_alignment", 1.0f);
    REQUIRE(mgr.loadFactory(1).ok());
    CHECK(raw(p, "force_alignment") == 1.0f); // untouched, not part of any preset
}

TEST_CASE("User preset save/load round trip is bit-identical", "[plugin][presets]")
{
    TempDir tmp;
    CartographerAudioProcessor p;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    scramble(p);
    const auto before = snapshot(p);
    REQUIRE(mgr.saveUser("My Patch", false).ok());
    CHECK(tmp.dir.getChildFile("My Patch.cartographerpreset").existsAsFile());
    CHECK(mgr.currentPresetName() == "My Patch");

    REQUIRE(mgr.loadFactory(0).ok());
    REQUIRE(snapshot(p) != before);

    const auto entries = mgr.list();
    const auto it = std::find_if(entries.begin(), entries.end(), [](const cp::PresetEntry& e) { return e.name == "My Patch"; });
    REQUIRE(it != entries.end());
    CHECK_FALSE(it->factory);
    REQUIRE(mgr.load(*it).ok());
    CHECK(snapshot(p) == before);
    CHECK(mgr.currentPresetName() == "My Patch");
    CHECK_FALSE(mgr.isModified());
}

TEST_CASE("The user preset file is APVTS state XML with a schema version", "[plugin][presets]")
{
    TempDir tmp;
    CartographerAudioProcessor p;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    REQUIRE(mgr.saveUser("Xml Check", false).ok());
    const auto xml = juce::parseXML(tmp.dir.getChildFile("Xml Check.cartographerpreset"));
    REQUIRE(xml != nullptr);
    CHECK(xml->hasTagName(p.getValueTreeState().state.getType()));
    CHECK(xml->getIntAttribute("schemaVersion", 0) == cp::kStateSchemaVersion);
}

TEST_CASE("Preset name sanitisation", "[plugin][presets]")
{
    const auto isSafe = [](const juce::String& s) {
        return s.isNotEmpty() && !s.containsAnyOf("/\\:*?\"<>|") && !s.startsWithChar('.') && !s.endsWithChar('.') &&
               s == s.trim() && s.length() <= PresetManager::kMaxNameLength;
    };
    CHECK(PresetManager::sanitizeName("Aurora") == "Aurora");
    CHECK(PresetManager::sanitizeName("  Deep Space  ") == "Deep Space");
    CHECK(isSafe(PresetManager::sanitizeName("../evil")));
    CHECK(isSafe(PresetManager::sanitizeName("..\\..\\evil")));
    CHECK(isSafe(PresetManager::sanitizeName("C:\\Windows\\x")));
    CHECK(isSafe(PresetManager::sanitizeName("a:b*c?d\"e<f>g|h")));
    CHECK(PresetManager::sanitizeName("../evil").containsIgnoreCase("evil"));
    CHECK(PresetManager::sanitizeName("").isEmpty());
    CHECK(PresetManager::sanitizeName("   ").isEmpty());
    CHECK(PresetManager::sanitizeName("...").isEmpty());
    CHECK(PresetManager::sanitizeName(juce::String("\t\n")).isEmpty());
    const auto longName = PresetManager::sanitizeName(juce::String::repeatedString("x", 500));
    CHECK(longName.length() == PresetManager::kMaxNameLength);
    CHECK(isSafe(longName));
    for (const char* reserved : {"CON", "nul", "Com1", "lpt9", "aux.txt"}) {
        INFO(reserved);
        const auto s = PresetManager::sanitizeName(reserved);
        CHECK(isSafe(s));
        CHECK(s.toUpperCase() != juce::String(reserved).toUpperCase());
    }
}

TEST_CASE("Saving with hostile or empty names stays inside the user directory", "[plugin][presets]")
{
    TempDir tmp;
    CartographerAudioProcessor p;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    const auto outside = tmp.dir.getParentDirectory();

    REQUIRE(mgr.saveUser("../evil", false).ok());
    REQUIRE(mgr.saveUser("..\\..\\evil2", false).ok());
    CHECK(outside.findChildFiles(juce::File::findFiles, false, "*.cartographerpreset").isEmpty());
    juce::Array<juce::File> inside = tmp.dir.findChildFiles(juce::File::findFiles, false, "*.cartographerpreset");
    CHECK(inside.size() == 2);
    for (const auto& f : inside) CHECK(f.getParentDirectory() == tmp.dir);

    CHECK(mgr.saveUser("", false).error == PresetError::invalidName);
    CHECK(mgr.saveUser("  ..  ", false).error == PresetError::invalidName);
    CHECK(mgr.saveUser(juce::String::repeatedString("y", 1000), false).ok());
    for (const auto& f : tmp.dir.findChildFiles(juce::File::findFiles, false, "*"))
        CHECK(f.getFileName().length() <= PresetManager::kMaxNameLength + 20);
}

TEST_CASE("Overwrite policy is explicit; factory names are reserved", "[plugin][presets]")
{
    TempDir tmp;
    CartographerAudioProcessor p;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    setPlain(p, "root", 30.0f);
    REQUIRE(mgr.saveUser("Twice", false).ok());
    setPlain(p, "root", 60.0f);
    const auto refused = mgr.saveUser("Twice", false);
    CHECK(refused.error == PresetError::alreadyExists);
    // Refused save leaves the stored preset intact.
    REQUIRE(mgr.loadFactory(0).ok());
    const auto entries = mgr.list();
    const auto it = std::find_if(entries.begin(), entries.end(), [](const cp::PresetEntry& e) { return e.name == "Twice"; });
    REQUIRE(it != entries.end());
    REQUIRE(mgr.load(*it).ok());
    CHECK(raw(p, "root") == 30.0f);

    setPlain(p, "root", 60.0f);
    REQUIRE(mgr.saveUser("Twice", true).ok());
    REQUIRE(mgr.loadFactory(0).ok());
    REQUIRE(mgr.load(*it).ok());
    CHECK(raw(p, "root") == 60.0f);

    CHECK(mgr.saveUser(PresetManager::factoryPresetName(1), true).error == PresetError::nameReserved);
    CHECK(mgr.saveUser(PresetManager::factoryPresetName(1).toUpperCase(), true).error == PresetError::nameReserved);
}

TEST_CASE("Corrupt, foreign and future-schema preset files are rejected and leave state untouched", "[plugin][presets]")
{
    TempDir tmp;
    CartographerAudioProcessor p;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    REQUIRE(mgr.loadFactory(2).ok());
    scramble(p);
    const auto name = mgr.currentPresetName();
    const auto before = snapshot(p);

    struct Case {
        const char* file;
        juce::String text;
        PresetError expected;
    };
    const std::vector<Case> cases = {
        {"empty", "", PresetError::corrupt},
        {"garbage", "this is not xml at all \x01\x02", PresetError::corrupt},
        {"truncated", "<CartographerState schemaVersion=\"1\"><PARAM id=\"root\" val", PresetError::corrupt},
        {"wrongroot", "<SomethingElse schemaVersion=\"1\"><PARAM id=\"root\" value=\"50\"/></SomethingElse>", PresetError::corrupt},
        {"future", validPresetXml(cp::kStateSchemaVersion + 1), PresetError::unsupportedVersion},
        {"noversion", "<CartographerState><PARAM id=\"root\" value=\"50\"/></CartographerState>", PresetError::corrupt},
        {"nonnumeric", validPresetXml(cp::kStateSchemaVersion, "banana"), PresetError::corrupt},
        {"nan", validPresetXml(cp::kStateSchemaVersion, "nan"), PresetError::corrupt},
        {"novalue", "<CartographerState schemaVersion=\"1\"><PARAM id=\"root\"/></CartographerState>", PresetError::corrupt},
    };
    for (const auto& c : cases) writeFile(tmp.dir.getChildFile(juce::String(c.file) + ".cartographerpreset"), c.text);

    const auto entries = mgr.list();
    for (const auto& c : cases) {
        INFO(c.file);
        const auto it = std::find_if(entries.begin(), entries.end(), [&c](const cp::PresetEntry& e) { return e.name == c.file; });
        REQUIRE(it != entries.end());
        const auto res = mgr.load(*it);
        CHECK_FALSE(res.ok());
        CHECK(res.error == c.expected);
        CHECK(res.message.isNotEmpty());
        CHECK(snapshot(p) == before);
        CHECK(mgr.currentPresetName() == name);
    }

    // A valid file next to the broken ones still loads (control).
    writeFile(tmp.dir.getChildFile("fine.cartographerpreset"), validPresetXml(cp::kStateSchemaVersion));
    const auto again = mgr.list();
    const auto fine = std::find_if(again.begin(), again.end(), [](const cp::PresetEntry& e) { return e.name == "fine"; });
    REQUIRE(fine != again.end());
    REQUIRE(mgr.load(*fine).ok());
    CHECK(raw(p, "root") == 50.0f);
}

TEST_CASE("A user preset with out-of-range or unknown values is clamped, never crashes", "[plugin][presets]")
{
    TempDir tmp;
    CartographerAudioProcessor p;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    writeFile(tmp.dir.getChildFile("wild.cartographerpreset"),
              "<CartographerState schemaVersion=\"1\"><PARAM id=\"root\" value=\"9999\"/><PARAM id=\"gravity\" value=\"-4\"/>"
              "<PARAM id=\"does_not_exist\" value=\"1\"/></CartographerState>");
    const auto entries = mgr.list();
    const auto it = std::find_if(entries.begin(), entries.end(), [](const cp::PresetEntry& e) { return e.name == "wild"; });
    REQUIRE(it != entries.end());
    REQUIRE(mgr.load(*it).ok());
    CHECK(raw(p, "root") == 72.0f);
    CHECK(raw(p, "gravity") == 0.0f);
}

TEST_CASE("Next and previous wrap around factory then user presets", "[plugin][presets]")
{
    TempDir tmp;
    CartographerAudioProcessor p;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    REQUIRE(mgr.saveUser("Zeta", false).ok());
    REQUIRE(mgr.saveUser("Alpha", false).ok());
    const auto entries = mgr.list();
    const int n = PresetManager::numFactoryPresets();
    REQUIRE(static_cast<int>(entries.size()) == n + 2);
    // Factory first in table order, then user presets sorted by name.
    for (int i = 0; i < n; ++i) {
        CHECK(entries[static_cast<std::size_t>(i)].factory);
        CHECK(entries[static_cast<std::size_t>(i)].name == PresetManager::factoryPresetName(i));
    }
    CHECK(entries[static_cast<std::size_t>(n)].name == "Alpha");
    CHECK_FALSE(entries[static_cast<std::size_t>(n)].factory);
    CHECK(entries[static_cast<std::size_t>(n + 1)].name == "Zeta");

    REQUIRE(mgr.loadFactory(0).ok());
    REQUIRE(mgr.loadPrevious().ok());
    CHECK(mgr.currentPresetName() == "Zeta");
    REQUIRE(mgr.loadNext().ok());
    CHECK(mgr.currentPresetName() == PresetManager::factoryPresetName(0));
    REQUIRE(mgr.loadNext().ok());
    CHECK(mgr.currentPresetName() == PresetManager::factoryPresetName(1));
    for (int i = 0; i < n + 2; ++i) REQUIRE(mgr.loadNext().ok());
    CHECK(mgr.currentPresetName() == PresetManager::factoryPresetName(1));

    // With no current preset, next starts at the first and previous at the last.
    p.getValueTreeState().state.removeProperty(PresetManager::kPresetNameProperty, nullptr);
    REQUIRE(mgr.loadNext().ok());
    CHECK(mgr.currentPresetName() == PresetManager::factoryPresetName(0));
    p.getValueTreeState().state.removeProperty(PresetManager::kPresetNameProperty, nullptr);
    REQUIRE(mgr.loadPrevious().ok());
    CHECK(mgr.currentPresetName() == "Zeta");
}

TEST_CASE("Next skips a corrupt user preset instead of getting stuck", "[plugin][presets]")
{
    TempDir tmp;
    CartographerAudioProcessor p;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    writeFile(tmp.dir.getChildFile("Broken.cartographerpreset"), "garbage");
    REQUIRE(mgr.saveUser("Zed", false).ok());
    REQUIRE(mgr.loadFactory(PresetManager::numFactoryPresets() - 1).ok());
    REQUIRE(mgr.loadNext().ok());
    CHECK(mgr.currentPresetName() == "Zed"); // "Broken" sorts first but is skipped
    REQUIRE(mgr.loadPrevious().ok());
    CHECK(mgr.currentPresetName() == PresetManager::factoryPresetName(PresetManager::numFactoryPresets() - 1));
}

TEST_CASE("Delete removes user presets only", "[plugin][presets]")
{
    TempDir tmp;
    CartographerAudioProcessor p;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    const auto factoryName = PresetManager::factoryPresetName(1);
    CHECK(mgr.deleteUser(factoryName).error == PresetError::readOnly);
    CHECK(mgr.deleteUser("Init").error == PresetError::readOnly);
    CHECK(PresetManager::numFactoryPresets() >= 6); // factory untouched

    REQUIRE(mgr.saveUser("Doomed", false).ok());
    const auto file = tmp.dir.getChildFile("Doomed.cartographerpreset");
    REQUIRE(file.existsAsFile());
    REQUIRE(mgr.deleteUser("Doomed").ok());
    CHECK_FALSE(file.exists());
    CHECK(mgr.deleteUser("Doomed").error == PresetError::notFound);
    CHECK(mgr.currentPresetName().isEmpty()); // the deleted preset was the current one

    // Traversal in a delete request cannot reach a file outside the directory.
    const auto outsideFile = tmp.dir.getParentDirectory().getChildFile("precious.cartographerpreset");
    REQUIRE(outsideFile.replaceWithText("keep"));
    CHECK_FALSE(mgr.deleteUser("../precious").ok());
    CHECK(outsideFile.existsAsFile());
}

TEST_CASE("Listing a missing user directory is empty, and saving creates it", "[plugin][presets]")
{
    TempDir tmp;
    CartographerAudioProcessor p;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    CHECK_FALSE(tmp.dir.exists());
    CHECK(static_cast<int>(mgr.list().size()) == PresetManager::numFactoryPresets());
    REQUIRE(mgr.saveUser("First", false).ok());
    CHECK(tmp.dir.isDirectory());
}

TEST_CASE("The default user directory lives under the per-user application data folder", "[plugin][presets]")
{
    const auto dir = PresetManager::defaultUserDirectory();
    CHECK(dir.getFileName() == "Presets");
    CHECK(dir.getParentDirectory().getFileName() == "Cartographer");
    CHECK(dir.isAChildOf(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)));
}

TEST_CASE("The preset name persists in the plugin state", "[plugin][presets][state]")
{
    CartographerAudioProcessor a, b;
    TempDir tmp;
    PresetManager mgrA(a.getValueTreeState(), tmp.dir);
    PresetManager mgrB(b.getValueTreeState(), tmp.dir);
    REQUIRE(mgrA.loadFactory(2).ok());
    juce::MemoryBlock blob;
    a.getStateInformation(blob);
    scramble(b);
    b.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    CHECK(mgrB.currentPresetName() == PresetManager::factoryPresetName(2));
    CHECK_FALSE(mgrB.isModified());
    setPlain(b, "gravity", 0.01f);
    CHECK(mgrB.isModified());
    // The schema version is unchanged by the additive property.
    const auto xml = juce::AudioProcessor::getXmlFromBinary(blob.getData(), static_cast<int>(blob.getSize()));
    REQUIRE(xml != nullptr);
    CHECK(xml->getIntAttribute("schemaVersion", 0) == cp::kStateSchemaVersion);
}

TEST_CASE("An old state without a preset name still loads", "[plugin][presets][state]")
{
    CartographerAudioProcessor a, b;
    TempDir tmp;
    PresetManager mgrB(b.getValueTreeState(), tmp.dir);
    setPlain(a, "root", 41.0f);
    auto state = a.getValueTreeState().copyState();
    state.removeProperty(PresetManager::kPresetNameProperty, nullptr);
    REQUIRE_FALSE(state.hasProperty(PresetManager::kPresetNameProperty));
    juce::MemoryBlock mb;
    if (const auto xml = state.createXml()) juce::AudioProcessor::copyXmlToBinary(*xml, mb);
    b.setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
    CHECK(raw(b, "root") == 41.0f);
    CHECK(mgrB.currentPresetName().isEmpty());
    CHECK_FALSE(mgrB.isModified());
}

TEST_CASE("isModified tracks edits against the loaded preset", "[plugin][presets]")
{
    CartographerAudioProcessor p;
    TempDir tmp;
    PresetManager mgr(p.getValueTreeState(), tmp.dir);
    REQUIRE(mgr.loadFactory(1).ok());
    CHECK_FALSE(mgr.isModified());
    const float old = raw(p, "p2_radius");
    setPlain(p, "p2_radius", old > 0.3f ? 0.2f : 0.4f);
    CHECK(mgr.isModified());
    setPlain(p, "p2_radius", old);
    CHECK_FALSE(mgr.isModified());
}

TEST_CASE("A loaded preset renders deterministically", "[plugin][presets]")
{
    CartographerAudioProcessor a, b;
    TempDir tmp;
    PresetManager mgrA(a.getValueTreeState(), tmp.dir);
    PresetManager mgrB(b.getValueTreeState(), tmp.dir);
    REQUIRE(mgrA.loadFactory(3).ok());
    scramble(b);
    REQUIRE(mgrB.loadFactory(3).ok());
    prepare(a, 48000.0, 256);
    prepare(b, 48000.0, 256);
    const auto ra = render(a, 12000, 256);
    const auto rb = render(b, 12000, 256);
    CHECK(ra.left == rb.left);
    CHECK(ra.right == rb.right);
    CHECK(allFinite(ra.left));
}

TEST_CASE("Preset bar constructs and the combo reflects preset names", "[plugin][presets][editor]")
{
    TempDir tmp;
    CartographerAudioProcessor p;
    p.getPresetManager().setUserDirectory(tmp.dir);
    REQUIRE(p.getPresetManager().saveUser("Bar Test", false).ok());
    REQUIRE(p.getPresetManager().loadFactory(1).ok());

    auto* editor = dynamic_cast<cp::CartographerEditor*>(p.createEditor());
    REQUIRE(editor != nullptr);
    std::unique_ptr<juce::AudioProcessorEditor> owner(editor);
    CHECK(editor->getWidth() == 900);
    CHECK(editor->getHeight() == 640);

    auto& bar = editor->presetBar();
    auto& combo = bar.combo();
    const auto entries = p.getPresetManager().list();
    REQUIRE(entries.size() > 1);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const int index = combo.indexOfItemId(static_cast<int>(i) + 1);
        INFO(entries[i].name);
        REQUIRE(index >= 0);
        CHECK(combo.getItemText(index) == entries[i].name);
    }
    CHECK(combo.getSelectedId() == 2); // factory preset 1 is loaded
    CHECK(bar.isVisible());
    CHECK(bar.getHeight() > 10);
    CHECK_FALSE(bar.isDeleteEnabled()); // factory presets are read-only

    // Choosing an item through the combo loads it.
    const int barTestId = static_cast<int>(entries.size()); // "Bar Test" is the last user preset
    combo.setSelectedId(barTestId, juce::sendNotificationSync);
    CHECK(p.getPresetManager().currentPresetName() == "Bar Test");
    CHECK(bar.isDeleteEnabled());

    // The bar does not overlap the planet chart's inspector or knobs at the small size.
    editor->setSize(760, 560);
    CHECK(bar.getBounds().getRight() <= editor->getWidth());
    auto snap = editor->createComponentSnapshot(editor->getLocalBounds());
    CHECK(snap.isValid());
}

TEST_CASE("Factory presets keep the belt off at the default radius and carry the default Rocks, Size and Width",
          "[plugin][presets][belt]")
{
    for (int i = 0; i < PresetManager::numFactoryPresets(); ++i) {
        INFO(PresetManager::factoryPresetName(i));
        bool sawLevel = false, sawRadius = false, sawCount = false, sawSize = false, sawWidth = false;
        for (const auto& [id, plain] : PresetManager::factoryPresetValues(i)) {
            if (id == "belt_count") {
                sawCount = true;
                CHECK(plain == 8.0f);
            }
            if (id == "belt_size") {
                sawSize = true;
                CHECK(plain == Catch::Approx(200.0f));
            }
            if (id == "belt_width") {
                sawWidth = true;
                CHECK(plain == Catch::Approx(0.006f));
            }
            if (id == "belt_level") {
                sawLevel = true;
                CHECK(plain == 0.0f);
            }
            if (id == "belt_radius") {
                sawRadius = true;
                CHECK(plain == Catch::Approx(0.3f));
            }
        }
        CHECK(sawLevel);
        CHECK(sawRadius);
        CHECK(sawCount);
        CHECK(sawSize);
        CHECK(sawWidth);
    }
}
