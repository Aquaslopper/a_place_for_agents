// canon.cpp — combined Alderich/Erathor setting layer (see canon.hpp).
#include "canon.hpp"
#include "game.hpp"

#include <algorithm>
#include <climits>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace apfa {
namespace {

constexpr uint32_t kChunkMagic = 0x4F4E4143u; // "CANO"
constexpr int kMaxStanding = 100;

bool validQuest(int id) { return id >= 0 && id < CQ_COUNT; }
bool validFaction(int id) { return id >= 0 && id < CFAC_FACTION_COUNT; }

int clampStanding(int v) { return std::max(-kMaxStanding, std::min(kMaxStanding, v)); }

bool isSettlementLike(OwSiteType t) {
    return t == OWS_HAMLET || t == OWS_TOWN || t == OWS_CITY || t == OWS_HARBOR;
}
bool isDungeonLike(OwSiteType t) {
    return t == OWS_CASTLE || t == OWS_CAVE || t == OWS_TOWER || t == OWS_TEMPLE ||
           t == OWS_RUINS || t == OWS_MANSION;
}

// ------------------------------------------------------------ quest table
const CanonQuestDef kQuests[CQ_COUNT] = {
    { CQ_LAMP_WATCH, "The Sixty-First Lamp", "Erathor — the Lantern Road",
      "Mother Sella, Temple of Aurel",
      "Tally three lit roads: enter three settlements or harbours, then carry the count (figures only) back to a temple road.",
      "Price: three roads walked. No name spoken at any wick.", 240, -1,
      CFAC_LANTERN_ORDER, 6, 3, 0, OWS_HAMLET, false, false, false },
    { CQ_SOUTHERN_CONVOY, "The Southern Convoy", "Alderich — the King's Road south",
      "Ansel, Keeper of the Last Gate",
      "Walk two settlements on the southern/eastern roads and tally what the convoy still needs: grain, salt pork, oil, iron.",
      "Price: paid in kind. The barns at Barrowgate, not the empty chest.", 360,
      CQ_LAMP_WATCH, CFAC_HALL_OF_THE_SUN, 5, 2, 0, OWS_HAMLET, false, false, false },
    { CQ_WESTWARD_LAMPS, "The Westward Lamps", "Alderich — across the Grey Weed Meridian",
      "Kerrin of the Quays, the Hollow Quay",
      "Take a boat to a harbour and bring back the count of grey flames leaning west. Figures only — nothing phrased as law.",
      "Price: the Nightscale's escrow silver is refused. Paid in kind, worth more.", 480,
      CQ_SOUTHERN_CONVOY, CFAC_HALL_OF_THE_SUN, 6, 0, 0, OWS_HARBOR, true, false, false },
    { CQ_IRON_CROWN_ROAD, "The Iron Crown Road", "Alderich — the Mournlands edge",
      "The Hall of the Sun (charge posted, keeper unnamed)",
      "Enter the ruin on the Iron Crown's road — Velmora's vault-road — and learn what muster waits below the grey crown. Do not touch the Mournstone.",
      "Price: names spoken at a hearth-fire, not a chest that reads zero.", 700,
      CQ_LANTERN_OF_MIRA, CFAC_IRON_BROTHERHOOD, 4, 0, 4, OWS_RUINS, false, false, true },
    { CQ_LANTERN_OF_MIRA, "The Lantern of Mira", "Alderich — the Lamp Shore",
      "Maren the Lampwright",
      "Visit a temple of the Veil lamps and count the grey flames. One of them drifts against the current, south.",
      "Price: a name spoken over every wick — entered, bound, and kept.", 520,
      CQ_WESTWARD_LAMPS, CFAC_LAMPWRIGHTS, 7, 0, 0, OWS_TEMPLE, false, true, false },
    { CQ_EMBERWATCH_CONVOY, "The Emberwatch Convoy", "Erathor — the eight-day grain road",
      "Petra Vale, Keeper of the Crown Ledger",
      "Walk the grain road to a deep city of the ash marches (danger 5+). Two months' stores is the whole frontier.",
      "Price: the toll-loan's audit clause. Every sack counted twice.", 650,
      CQ_IRON_CROWN_ROAD, CFAC_REGREGENCY, 5, 0, 5, OWS_CITY, false, false, false },
    { CQ_ASSESSMENT, "The Assessor's Figures", "Erathor — the Flame-and-name inquiry",
      "Petra Vale, for the High Assize",
      "Sight three grey flames leaning west — at harbours and ruins — then return the figures to a temple road. No fresh royal name is evidence.",
      "Price: the count, not the name. The Prince stays under the court's protection.", 540,
      CQ_EMBERWATCH_CONVOY, CFAC_REGREGENCY, 5, 0, 0, OWS_TEMPLE, false, false, false },
    { CQ_A_NAME_NOT_SPENT, "A Name Not Spent", "Both shores — the Ward of the True Word",
      "Tola Renwick & Mother Sella (joint tally)",
      "With the westward figures and Mira's lantern tallied, seal the Ward at any temple: figures only, entered and bound — never a name burned for fuel.",
      "Price: a name entered stands bound until the debt is paid.", 900,
      CQ_ASSESSMENT, CFAC_HALL_OF_THE_SUN, 8, 0, 0, OWS_TEMPLE, false, true, false },
    { CQ_SIXTY_SECOND_LAMP, "The Sixty-Second Lamp", "Erathor — below the Barrow stair",
      "The temple book (the steadier hand)",
      "Descend a danger-6+ ruin on the Barrow stair's road — the stair goes down and west. Light no lamp with a name; enter it as owed.",
      "Price: one lamp owed to the road.", 1200,
      CQ_A_NAME_NOT_SPENT, CFAC_LANTERN_ORDER, 10, 0, 6, OWS_RUINS, false, false, true },
};

const CanonFactionDef kFactions[CFAC_FACTION_COUNT] = {
    { CFAC_LANTERN_ORDER, "Lantern Order", "Erathor", "Temple of Aurel, Aurenhold",
      "Keeps the First Flame, the street-lanterns, and the barrow wards. Counts honestly, now." },
    { CFAC_REGREGENCY, "The Regency (Crown)", "Erathor", "Palace Hill, Aurenhold",
      "Queen-Regent Elira's council: order, the Lantern Road, the Oath — and a winter-short ledger." },
    { CFAC_CASSIANS_PARTY, "Cassian's Party", "Erathor", "The Ashen Marches",
      "Duke Cassian's vacancy case and the wall that faces inward, toward Aurenhold." },
    { CFAC_IRONKIN, "Ironkin Council & Ledger Houses", "Erathor", "Stonebridge and the Ironvein",
      "Steel, the mint, and the Toll Loan with its audit clause. Lends to its own paperwork." },
    { CFAC_THORNWOOD_WARDENS, "Thornwood Wardens", "Both shores", "The Holt / Thornwatch",
      "Keepers of the treeline. One grey wind took three of them; the Rune still owes for their names." },
    { CFAC_NIGHTSCALE, "The Nightscale", "Alderich", "The Hollow Quay counting-house",
      "The Faceless Hand's secret-traders. A silence owed forever is their favourite currency." },
    { CFAC_SANCTUM_OF_LIGHT, "Sanctum of Light", "Alderich", "Alderhelm",
      "Solvar's church under High Matron Elira. Demands the grey lamp for Alderhelm; Maren refuses." },
    { CFAC_CIRCLE_OF_SPHERES, "Circle of the Spheres", "Alderich", "Spire of the Circle",
      "Archmage Vell's chartered keepers of the nine spheres and the sealed Dark licences." },
    { CFAC_HALL_OF_THE_SUN, "Hall of the Sun", "Alderich", "Alderhelm",
      "King Aldric IV's court: the Stillmoon oath, the sealed tally, and a chest that reads zero." },
    { CFAC_LAMPWRIGHTS, "Lampwrights of Mirrormere", "Alderich", "The Lamp Shore",
      "Maren's kiln. One notch per grey flame, counted weekly since Frostmoon." },
    { CFAC_IRON_BROTHERHOOD, "Iron Brotherhood", "Alderich", "Anvil Gate & the roads",
      "Sword and shield to the highest bidder; two Brothers dead below the gate this winter." },
};

// ------------------------------------------------------------ place table
// fixedName entries are hand-placed in the start continent by
// overworld_gen.cpp (planStartSites) and titled exactly on entry.
// Generic sites fall through to the directional overlay below.
const CanonPlaceDef kPlaces[] = {
    // Erathor (west)
    { "Aurenhold", "Aurenhold", "Palace Hill and the Lantern Quarter; the Dimming began on these streets.", 0, 2, static_cast<DunTheme>(-1), true },
    { "Gullhaven", "Gullhaven", "Tidewater port; the Grey Gull came home masterless to this quay.", 0, 1, static_cast<DunTheme>(-1), true },
    { "Stonebridge", "Stonebridge", "Mint and bridge-toll town; Ironvein steel is weighed here twice.", 0, 2, static_cast<DunTheme>(-1), true },
    { "Emberwatch", "Emberwatch", "Volcano garrison town; two months' grain against a very long winter.", 0, 5, static_cast<DunTheme>(-1), true },
    { "Duskmere", "Duskmere", "Fen town on stilts; lamp-oil for every lantern in the kingdom.", 0, 3, static_cast<DunTheme>(-1), true },
    { "Thornrest", "Thornrest", "Sylvari grove-town; reachable only by daylight under a Warden's escort.", 0, 2, static_cast<DunTheme>(-1), true },
    { "Highspire", "Highspire", "Academy town under the Hollow Tower; boots, constantly, are imported.", 0, 3, static_cast<DunTheme>(-1), true },
    { "Dragonspire Barrow", "Dragonspire Barrow", "Tomb of the last dragon. The King entered in 409 FY and is officially only delayed.", 0, 4, TH_VOLCANO, true },
    { "Sunken Temple of Vael", "Sunken Temple of Vael", "Drowned Spire-temple under the Duskmere lake; golems and black water.", 0, 3, TH_MIRE, true },
    { "The Emberdeep Mines", "The Emberdeep Mines", "The Below, leaking. Ash-steel, ember-imps, and shafts no map survives.", 0, 5, TH_MINE, true },
    { "Ruins of Kharum", "Ruins of Kharum", "Vael fortress-palace, sealed 190 FY. Its golem has never missed a step — lately disputed.", 0, 3, TH_SANCTUM, true },
    { "The Hollow Tower", "The Hollow Tower", "The Conclave's trial-tower. The top floor changes; never count floors from inside.", 0, 3, TH_CRYSTAL, true },
    { "Barrow of the Lantern Knights", "Barrow of the Lantern Knights", "First expedition's tomb, off the Lantern Road. The Order re-seals it yearly; the seals are the puzzle.", 0, 2, TH_CRYPT, true },
    // Alderich (east / south-east)
    { "Alderhelm", "Alderhelm", "White-stone capital under the Hill of Crowns; Day of Crowning fair books out a year ahead.", 1, 2, static_cast<DunTheme>(-1), true },
    { "Stormhaven", "Stormhaven", "Chief port of the western duchies; the chain at the quay mouth, the Hollow Quay below it.", 1, 2, static_cast<DunTheme>(-1), true },
    { "Ironhold", "Ironhold", "The Anvil Gate stronghold; forge-fire greyer by three shades since Fademoon.", 1, 4, static_cast<DunTheme>(-1), true },
    { "Thornwatch", "Thornwatch", "The Wardens' seat amid the old trees; the treeline is the wall.", 1, 3, static_cast<DunTheme>(-1), true },
    { "Ravensbridge", "Ravensbridge", "Market town at the Silverflow bridge; the Treasury's richest week is here.", 1, 2, static_cast<DunTheme>(-1), true },
    { "Silverford", "Silverford", "River town where the Silverflow widens; every sandbar named by the boatmen.", 1, 2, static_cast<DunTheme>(-1), true },
    { "Saltmere", "Saltmere", "Salt-and-fish port with a Grey Market at ebb tide that no customs ledger names.", 1, 2, static_cast<DunTheme>(-1), true },
    { "Highcrag", "Highcrag", "Gate-town where Embervein ore is weighed — royalty taken in ironmarks.", 1, 4, static_cast<DunTheme>(-1), true },
    { "Mirrormere", "Mirrormere", "Fishing village on the Still Lake, which shows not faces but fates.", 1, 2, static_cast<DunTheme>(-1), true },
    { "The Lamp Shore", "The Lamp Shore", "Where Veil lamps are set adrift with a name spoken over each wick. Maren's kiln is here.", 1, 2, static_cast<DunTheme>(-1), true },
    { "Thornhollow", "Thornhollow", "Charcoal-burners' village at Thornwood's edge; the edge-path is watched, not walled.", 1, 3, static_cast<DunTheme>(-1), true },
    { "Hollow Quay", "Hollow Quay", "Blank manifests and the Nightscale counting-house. The Far Lantern leans south at dusk.", 1, 2, TH_MIRE, true },
    { "Barrowgate", "Barrowgate", "Watch-village where the King's Road is barred at dusk; ash-fires stand in ranks beyond.", 1, 3, static_cast<DunTheme>(-1), true },
    { "Eastern Ford", "Eastern Ford", "Serrick's Stone: a knife in grey stone where one Warden held the gap alone. No body was found.", 1, 3, TH_ROOTED, true },
    { "Velmora, the Mournstone Vault", "Velmora — the Mournstone Vault", "Fallen capital of the necromancer-emperors. Do not touch the Mournstone.", 1, 5, TH_CRYPT, true },
    { "The Embervein Deep Seal", "The Embervein Deep Seal", "Second-Age seal over a singing hollow. Clan delvers only, by the Thane's leave.", 1, 4, TH_MINE, true },
    { "The Sunken Bell Depths", "The Sunken Bell Depths", "A Second-Age bell rings once a year for the drowned — and rang twice, upstream, in winter 412.", 1, 3, TH_MIRE, true },
    { "The Last Gate & Barrow Road", "The Last Gate & Barrow Road", "Where the King's Road meets the Mournlands. The dead do not come over the gate; they stand and look, which is worse.", 1, 3, TH_HEATH, true },
    { "Third Drawer Vault", "The Third Drawer Vault", "The Spire's paper vault. Its third seal was found broken; beneath the licences lay nine names.", 1, 2, TH_SANCTUM, true },
};

const CanonPlaceDef kOverlayPlaces[] = {
    { "", "Aurenhold charter roads", "West-shore charter roads under one Dimming sky.", 0, 0, static_cast<DunTheme>(-1), false },
    { "", "Gullhaven roads", "Piers and pilot-boats for the western crossing.", 0, 0, static_cast<DunTheme>(-1), false },
    { "", "Stonebridge toll roads", "Toll-bridge roads; every cart weighed, every coin counted.", 0, 0, static_cast<DunTheme>(-1), false },
    { "", "Emberwatch convoy stops", "Grain-convoy way-stops on the eight-day road.", 0, 0, static_cast<DunTheme>(-1), false },
    { "", "Duskmere fen roads", "Fen channels and lamp-oil boats.", 0, 0, static_cast<DunTheme>(-1), false },
    { "", "Thornrest treaty edge", "The treaty edge of the Thornwood.", 0, 0, static_cast<DunTheme>(-1), false },
    { "", "Highspire foot roads", "Wind-scoured tower-foot paths.", 0, 0, static_cast<DunTheme>(-1), false },
    { "", "Kharum sealed roads", "Sealed Vael roads in the Ironvein foothills.", 0, 0, TH_SANCTUM, false },
    { "", "Dragonspire Barrow roads", "Barrow roads under the Storm Peaks.", 0, 0, TH_VOLCANO, false },
    { "", "Sunken Temple roads", "Drowned-temple roads and black water.", 0, 0, TH_MIRE, false },
    { "", "Hollow Tower roads", "Tower roads where doors alter their count.", 0, 0, TH_CRYSTAL, false },
    { "", "Alderhelm charter roads", "White-stone charter roads under the Hill of Crowns.", 1, 0, static_cast<DunTheme>(-1), false },
    { "", "Stormhaven quay roads", "Quay roads, customs and blank manifests.", 1, 0, static_cast<DunTheme>(-1), false },
    { "", "Ravensbridge roads", "Bridge-market roads on the Silverflow.", 1, 0, static_cast<DunTheme>(-1), false },
    { "", "Ironhold Anvil Gate roads", "Forge roads under the Anvil Gate.", 1, 0, static_cast<DunTheme>(-1), false },
    { "", "Thornwatch Holt roads", "Holt roads where the treeline is the wall.", 1, 0, static_cast<DunTheme>(-1), false },
    { "", "Mirrormere shore roads", "Shore roads by the Still Lake.", 1, 0, static_cast<DunTheme>(-1), false },
    { "", "Barrowgate road", "The barred road south; no free trade beyond the Last Gate.", 1, 0, static_cast<DunTheme>(-1), false },
    { "", "Mournstone roads", "Ash roads toward the Vault. Do not touch the Mournstone.", 1, 0, TH_CRYPT, false },
    { "", "Embervein Seal roads", "Seal roads above the singing seam.", 1, 0, TH_MINE, false },
    { "", "Emberdeep Mines roads", "Mine roads where the Below leaks; Spirit-wards advised.", 0, 0, TH_MINE, false },
    { "", "Lantern Knights Barrow roads", "Sealed-tomb roads off the Lantern Road.", 0, 0, TH_CRYPT, false },
    { "", "Sunken Bell roads", "River roads; no boat, no light, no answer on the Bell's night.", 1, 0, TH_MIRE, false },
    { "", "Last Gate roads", "Roads to the barred gate; ash-fires beyond.", 1, 0, TH_HEATH, false },
};

int siteDanger(const CanonPlaceDef* place, int tx, int ty) {
    int d = owDangerTier(tx, ty);
    if (place && place->dangerMin > d) d = place->dangerMin;
    return std::max(1, std::min(6, d));
}

uint32_t fnv1a(const void* data, size_t n) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 16777619u; }
    return h;
}

int tallyNeedFor(int questId) {
    if (!validQuest(questId)) return 0;
    const CanonQuestDef& d = kQuests[questId];
    if (d.tallyNeed > 0) return d.tallyNeed;
    if (questId == CQ_ASSESSMENT) return 3;
    return 1;
}

bool tallyCounted(const CanonState& s, int questId, uint32_t h) {
    if (!validQuest(questId)) return false;
    for (int i = 0; i < 4; ++i) if (s.tallySite[questId][i] == h && h != 0) return true;
    return false;
}
bool tallyAdd(CanonState& s, int questId, uint32_t h) {
    if (!validQuest(questId) || h == 0 || tallyCounted(s, questId, h)) return false;
    for (int i = 0; i < 4; ++i)
        if (s.tallySite[questId][i] == 0) { s.tallySite[questId][i] = h; return true; }
    return false;
}

int questGoalNow(const CanonState& s, int questId) {
    if (!validQuest(questId)) return 0;
    if (questId == CQ_ASSESSMENT) return std::min(3, s.tallyGrey);
    return s.quests[questId].progress;
}

void refreshReady(CanonState& s, int questId) {
    if (!validQuest(questId)) return;
    auto& q = s.quests[questId];
    if (q.state == CQS_ACTIVE && questGoalNow(s, questId) >= tallyNeedFor(questId))
        q.state = CQS_READY;
}

} // namespace

// ------------------------------------------------------------------ state
void canonResetState(CanonState& s) { s = CanonState{}; }

const CanonQuestDef& canonQuestDef(int questId) {
    static const CanonQuestDef kEmpty{};
    return validQuest(questId) ? kQuests[questId] : kEmpty;
}
const CanonFactionDef& canonFactionDef(int factionId) {
    static const CanonFactionDef kEmpty{};
    return validFaction(factionId) ? kFactions[factionId] : kEmpty;
}
int canonStanding(const CanonState& s, int factionId) {
    return validFaction(factionId) ? clampStanding(s.faction[factionId]) : 0;
}
void canonAdjustFaction(CanonState& s, int factionId, int delta) {
    if (!validFaction(factionId)) return;
    s.faction[factionId] = clampStanding(s.faction[factionId] + delta);
}

CanonQuestState canonQuestStateOf(const CanonState& s, int questId) {
    return validQuest(questId) ? s.quests[questId].state : CQS_LOCKED;
}
int canonQuestProgress(const CanonState& s, int questId) {
    return validQuest(questId) ? questGoalNow(s, questId) : 0;
}
bool canonFlag(const CanonState& s, int flagId) {
    return flagId >= 0 && flagId < CF_FLAG_COUNT && s.flags[flagId] != 0;
}
void canonSetFlag(CanonState& s, int flagId) {
    if (flagId >= 0 && flagId < CF_FLAG_COUNT) s.flags[flagId] = 1;
}

bool canonQuestAcceptable(const CanonState& s, int questId) {
    if (!validQuest(questId)) return false;
    const CanonQuestState st = s.quests[questId].state;
    if (st == CQS_OFFERED || st == CQS_ACTIVE || st == CQS_READY || st == CQS_DONE) return true;
    const int pre = kQuests[questId].prerequisite;
    if (pre < 0) return true;
    if (s.quests[pre].state != CQS_DONE) return false;
    if (questId == CQ_A_NAME_NOT_SPENT)
        return s.quests[CQ_LANTERN_OF_MIRA].state == CQS_DONE;
    return true;
}

void canonQuestOffer(CanonState& s, int questId) {
    if (!validQuest(questId)) return;
    if (s.quests[questId].state == CQS_LOCKED && canonQuestAcceptable(s, questId))
        s.quests[questId].state = CQS_OFFERED;
}

void canonQuestAccept(CanonState& s, int questId) {
    if (!validQuest(questId)) return;
    auto& q = s.quests[questId];
    if (q.state == CQS_LOCKED) canonQuestOffer(s, questId);
    if (q.state == CQS_OFFERED) q.state = CQS_ACTIVE;
    refreshReady(s, questId);
}

bool canonQuestAdvance(CanonState& s, int questId, int by) {
    if (!validQuest(questId) || by <= 0) return false;
    auto& q = s.quests[questId];
    if (q.state != CQS_ACTIVE && q.state != CQS_OFFERED) return false;
    if (q.state == CQS_OFFERED) q.state = CQS_ACTIVE;
    if (questId == CQ_ASSESSMENT) {
        s.tallyGrey = std::min(3, s.tallyGrey + by);
    } else {
        q.progress = std::min(tallyNeedFor(questId), q.progress + by);
    }
    refreshReady(s, questId);
    return true;
}

void canonQuestComplete(CanonState& s, int questId, bool& outSealedWard) {
    outSealedWard = false;
    if (!validQuest(questId)) return;
    auto& q = s.quests[questId];
    if (q.state == CQS_DONE) return;
    q.state = CQS_DONE;
    if (questId == CQ_ASSESSMENT) q.progress = 3;
    else q.progress = tallyNeedFor(questId);
    ++s.codexSeen;
    const CanonQuestDef& d = kQuests[questId];
    if (d.faction >= 0) canonAdjustFaction(s, d.faction, d.factionDelta);

    switch (questId) {
        case CQ_WESTWARD_LAMPS:
            canonSetFlag(s, CF_NIGHTSCALE_REFUSED);
            canonSetFlag(s, CF_PAID_IN_KIND);
            canonSetFlag(s, CF_FIGURES_ONLY);
            canonAdjustFaction(s, CFAC_NIGHTSCALE, -4);
            break;
        case CQ_LANTERN_OF_MIRA:
            canonSetFlag(s, CF_FIRST_GREY_WEST);
            break;
        case CQ_ASSESSMENT:
            canonSetFlag(s, CF_FIRST_GREY_WEST);
            break;
        case CQ_A_NAME_NOT_SPENT:
            canonSetFlag(s, CF_WARD_SEALED);
            canonSetFlag(s, CF_FIGURES_ONLY);
            canonSetFlag(s, CF_NAME_NOT_SPENT);
            outSealedWard = true;
            break;
        case CQ_SIXTY_SECOND_LAMP:
            canonSetFlag(s, CF_HOUR_BEHIND);
            canonSetFlag(s, CF_FIRST_GREY_WEST);
            break;
        default:
            break;
    }
    // Unblock the next boards.
    for (int i = 0; i < CQ_COUNT; ++i) canonQuestOffer(s, i);
}

// ------------------------------------------------------------ story data
// Every canon word the player reads or hears - prologue, chapter
// narration/objectives/openings, all nine giver scripts, temple lines,
// epilogue - lives in the shipped game data file
// assets/story/canon_story.txt and is loaded here at runtime. This file
// keeps only the systems logic (quest chain, stages, payouts); it does
// not contain story text and nothing is fetched or assembled from the
// lore repositories. One campaign in nine chapters: the Dimming began
// in 409 FY when the King entered the Dragonspire Barrow and was
// officially only delayed; the tally-keeper carries figures between
// the shores under the Ward of the True Word - figures may cross, a
// living royal name may never be spent at a wick.
namespace {

struct QuestScript {
    std::vector<std::string> offer, progress, ready;
    std::string done;
};
struct TempleLines {
    std::vector<std::string> assessmentReady, sixtyReady, assessmentActive;
    std::string heal;
};

CanonStoryChapter gStory[CQ_COUNT];
QuestScript gScripts[CQ_COUNT];
TempleLines gTemple;
std::string gPrologueText, gEpilogueText;
std::vector<std::string> gPrologueLines, gEpilogueLines;
bool gStoryLoaded = false;
bool gStoryTried = false;

const int kStoryChain[CQ_COUNT] = {
    CQ_LAMP_WATCH, CQ_SOUTHERN_CONVOY, CQ_WESTWARD_LAMPS, CQ_LANTERN_OF_MIRA,
    CQ_IRON_CROWN_ROAD, CQ_EMBERWATCH_CONVOY, CQ_ASSESSMENT, CQ_A_NAME_NOT_SPENT,
    CQ_SIXTY_SECOND_LAMP,
};

int chainIndexOf(int questId) {
    for (int i = 0; i < CQ_COUNT; ++i) if (kStoryChain[i] == questId) return i;
    return -1;
}

int questIdNamed(const std::string& tok) {
    static const char* kNames[CQ_COUNT] = {
        "CQ_LAMP_WATCH", "CQ_SOUTHERN_CONVOY", "CQ_WESTWARD_LAMPS", "CQ_IRON_CROWN_ROAD",
        "CQ_LANTERN_OF_MIRA", "CQ_EMBERWATCH_CONVOY", "CQ_ASSESSMENT", "CQ_A_NAME_NOT_SPENT",
        "CQ_SIXTY_SECOND_LAMP",
    };
    for (int i = 0; i < CQ_COUNT; ++i) if (tok == kNames[i]) return i;
    return -1;
}

std::string trimCopy(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}

bool isValueKey(const std::string& k) {
    return k == "title" || k == "objective" || k == "narration" || k == "text" ||
           k == "shore" || k == "unlock" || k == "source" || k == "body";
}
bool isLinesKey(const std::string& k) {
    return k == "lines" || k == "opening" || k == "offer" || k == "progress" ||
           k == "ready" || k == "done" || k == "assessment_ready" ||
           k == "sixty_ready" || k == "assessment_active" || k == "heal";
}

enum StorySection { SS_NONE, SS_PROLOGUE, SS_EPILOGUE, SS_CHAPTER, SS_QUEST, SS_TEMPLE, SS_CODEX };

std::vector<CanonCodexEntry> gCodex;
CanonCodexEntry gPendingCodex;
bool gPendingCodexActive = false;

void storyFinalizeCodex() {
    if (gPendingCodexActive && !gPendingCodex.title.empty())
        gCodex.push_back(gPendingCodex);
    gPendingCodex = CanonCodexEntry{};
    gPendingCodexActive = false;
}

void storyApplyValue(StorySection sec, int q, const std::string& key, const std::string& val) {
    if (sec == SS_PROLOGUE && key == "text") gPrologueText = val;
    else if (sec == SS_EPILOGUE && key == "text") gEpilogueText = val;
    else if (sec == SS_CHAPTER && q >= 0) {
        if (key == "title") gStory[q].title = val;
        else if (key == "objective") gStory[q].objective = val;
        else if (key == "narration") gStory[q].narration = val;
    } else if (sec == SS_CODEX) {
        if (key == "title") gPendingCodex.title = val;
        else if (key == "shore") gPendingCodex.shore = val;
        else if (key == "source") gPendingCodex.source = val;
        else if (key == "body") gPendingCodex.body = val;
        else if (key == "unlock") gPendingCodex.unlockQuest = questIdNamed(val);
    }
}

void storyApplyLines(StorySection sec, int q, const std::string& key,
                     const std::vector<std::string>& lines) {
    if (lines.empty()) return;
    if (sec == SS_PROLOGUE && key == "lines") gPrologueLines = lines;
    else if (sec == SS_EPILOGUE && key == "lines") gEpilogueLines = lines;
    else if (sec == SS_CHAPTER && q >= 0 && key == "opening") gStory[q].opening = lines;
    else if (sec == SS_QUEST && q >= 0) {
        if (key == "offer") gScripts[q].offer = lines;
        else if (key == "progress") gScripts[q].progress = lines;
        else if (key == "ready") gScripts[q].ready = lines;
        else if (key == "done") gScripts[q].done = lines.front();
    } else if (sec == SS_TEMPLE) {
        if (key == "assessment_ready") gTemple.assessmentReady = lines;
        else if (key == "sixty_ready") gTemple.sixtyReady = lines;
        else if (key == "assessment_active") gTemple.assessmentActive = lines;
        else if (key == "heal") gTemple.heal = lines.front();
    }
}

bool parseStoryStream(std::istream& in) {
    StorySection sec = SS_NONE;
    int secQuest = -1;
    std::string mode;                 // "", "value", "lines"
    std::string curKey, curValue;
    std::vector<std::string> curLines;
    auto flush = [&]() {
        if (mode == "value") storyApplyValue(sec, secQuest, curKey, curValue);
        else if (mode == "lines") storyApplyLines(sec, secQuest, curKey, curLines);
        mode.clear(); curKey.clear(); curValue.clear(); curLines.clear();
    };
    std::string raw;
    while (std::getline(in, raw)) {
        const std::string line = trimCopy(raw);
        if (line.empty()) {
            if (mode == "value" && !curValue.empty() &&
                curValue.find("\n\n") == std::string::npos)
                curValue += "\n\n";
            continue;
        }
        if (line[0] == '#') continue;
        if (line[0] == '@') {
            flush();
            std::string name = line.substr(1);
            std::string arg;
            const size_t sp = name.find_first_of(" \t");
            if (sp != std::string::npos) { arg = trimCopy(name.substr(sp + 1)); name = name.substr(0, sp); }
            if (sec == SS_CODEX) storyFinalizeCodex();
            secQuest = questIdNamed(arg);
            if (name == "prologue") sec = SS_PROLOGUE;
            else if (name == "epilogue") sec = SS_EPILOGUE;
            else if (name == "chapter") sec = SS_CHAPTER;
            else if (name == "quest") sec = SS_QUEST;
            else if (name == "temple") sec = SS_TEMPLE;
            else if (name == "codex") { sec = SS_CODEX; gPendingCodex = CanonCodexEntry{}; gPendingCodexActive = true; }
            else sec = SS_NONE;
            continue;
        }
        if (line[0] == '"' && mode == "lines") { curLines.push_back(line); continue; }
        // key=value ?
        {
            const size_t eq = line.find('=');
            if (eq != std::string::npos) {
                const std::string key = trimCopy(line.substr(0, eq));
                if (isValueKey(key)) {
                    flush();
                    mode = "value"; curKey = key;
                    curValue = trimCopy(line.substr(eq + 1));
                    continue;
                }
            }
        }
        // key: dialogue block?
        if (line.back() == ':') {
            const std::string key = trimCopy(line.substr(0, line.size() - 1));
            if (isLinesKey(key)) {
                flush();
                mode = "lines"; curKey = key;
                continue;
            }
        }
        if (mode == "value") {
            if (curValue.size() >= 2 && curValue.compare(curValue.size() - 2, 2, "\n\n") == 0)
                curValue += line;
            else if (!curValue.empty())
                curValue += " " + line;
            else
                curValue = line;
        }
    }
    flush();
    storyFinalizeCodex();
    return !gPrologueText.empty() || !gCodex.empty();
}

std::string storyFilePath() {
    std::vector<std::string> candidates;
    if (const char* env = std::getenv("APFA_ASSETS_DIR")) {
        std::string d = env;
        if (!d.empty() && d.back() != '/') d += '/';
        candidates.push_back(d + "story/canon_story.txt");
    }
#if defined(PLATFORM_WEB)
    candidates.push_back("/assets/story/canon_story.txt");
#endif
    candidates.push_back("assets/story/canon_story.txt");
    candidates.push_back("../assets/story/canon_story.txt");
    {
        std::string app = GetApplicationDirectory();
        if (!app.empty()) candidates.push_back(app + "assets/story/canon_story.txt");
    }
    for (const std::string& c : candidates) {
        std::ifstream probe(c);
        if (probe.good()) return c;
    }
    return candidates.empty() ? std::string() : candidates.front();
}

void ensureStoryLoaded() {
    if (gStoryTried) return;
    gStoryTried = true;
    const std::string path = storyFilePath();
    if (path.empty()) return;
    std::ifstream in(path);
    if (!in.good()) return;
    gStoryLoaded = parseStoryStream(in);
    for (int i = 0; i < CQ_COUNT; ++i) gStory[i].quest = i;
    // The codex of both worlds ships beside the story file.
    {
        std::string cpath = path;
        const std::string tag = "canon_story.txt";
        const size_t at = cpath.rfind(tag);
        if (at != std::string::npos) cpath.replace(at, tag.size(), "canon_codex.txt");
        std::ifstream cin(cpath);
        if (cin.good()) parseStoryStream(cin);
    }
}

void pushScriptLine(std::vector<CanonDialogLine>& lines, int face,
                    const std::string& speaker, const std::string& text, int progress) {
    if (text.empty()) return;
    if (text.find('%') != std::string::npos) {
        char buf[640];
        std::snprintf(buf, sizeof(buf), text.c_str(), progress);
        lines.push_back({ face, speaker, buf });
    } else {
        lines.push_back({ face, speaker, text });
    }
}

void pushHealLine(std::vector<CanonDialogLine>& lines, int face, const std::string& speaker) {
    if (!gTemple.heal.empty())
        lines.push_back({ face, speaker, gTemple.heal });
    else
        lines.push_back({ face, speaker, "\"Catch your breath and steady your hands. Let me tend your wounds.\"" });
}

} // namespace

bool canonLoadStoryData() {
    ensureStoryLoaded();
    return gStoryLoaded;
}

const CanonStoryChapter& canonStoryChapter(int questId) {
    static const CanonStoryChapter kEmpty;
    ensureStoryLoaded();
    return validQuest(questId) ? gStory[questId] : kEmpty;
}

int canonStoryCurrentQuest(const CanonState& s) {
    for (int i = 0; i < CQ_COUNT; ++i) {
        const int q = kStoryChain[i];
        if (s.quests[q].state != CQS_DONE) return q;
    }
    return -1;
}

bool canonStoryComplete(const CanonState& s) { return canonStoryCurrentQuest(s) < 0; }

const char* canonStoryPrologue() {
    ensureStoryLoaded();
    return gPrologueText.c_str();
}

const char* canonStoryEpilogue() {
    ensureStoryLoaded();
    return gEpilogueText.c_str();
}

std::string canonStoryProgressLine(const CanonState& s) {
    const int cur = canonStoryCurrentQuest(s);
    if (cur < 0) return "The road is kept. The tally stands on both shores.";
    ensureStoryLoaded();
    char buf[192];
    std::snprintf(buf, sizeof(buf), "The road continues: %s", gStory[cur].title.c_str());
    return buf;
}

std::vector<CanonDialogLine> canonStoryNextOpening(const CanonState& s, int completedQuestId,
                                                   int face, const std::string& speaker) {
    (void)s;
    ensureStoryLoaded();
    std::vector<CanonDialogLine> lines;
    const int idx = chainIndexOf(completedQuestId);
    if (idx < 0) return lines;
    if (idx >= CQ_COUNT - 1) {
        for (const std::string& t : gEpilogueLines) lines.push_back({ face, speaker, t });
        return lines;
    }
    const CanonStoryChapter& next = gStory[kStoryChain[idx + 1]];
    for (const std::string& t : next.opening) lines.push_back({ face, speaker, t });
    return lines;
}

int canonCodexTotal() {
    ensureStoryLoaded();
    return (int)gCodex.size();
}

static bool codexUnlocked(const CanonState& s, const CanonCodexEntry& e) {
    return e.unlockQuest < 0 ||
           (validQuest(e.unlockQuest) && s.quests[e.unlockQuest].state == CQS_DONE);
}

int canonCodexCount(const CanonState& s) {
    ensureStoryLoaded();
    int n = 0;
    for (const auto& e : gCodex) if (codexUnlocked(s, e)) ++n;
    return n;
}

const CanonCodexEntry* canonCodexEntry(const CanonState& s, int unlockedIndex) {
    if (unlockedIndex < 0) return nullptr;
    ensureStoryLoaded();
    int n = 0;
    for (const auto& e : gCodex) {
        if (!codexUnlocked(s, e)) continue;
        if (n++ == unlockedIndex) return &e;
    }
    return nullptr;
}

// ------------------------------------------------------------------ dialogue
// Speaks the giver scripts loaded from assets/story/canon_story.txt.
// town.cpp calls this and pays out a ready turn-in; the words played are
// exactly the words in the data file, per quest and per stage.
std::vector<CanonDialogLine> canonGiverDialog(CanonState& s, int questId, int face,
                                              const std::string& speaker,
                                              const std::string& targetHint,
                                              int& outRewardGil, bool& outSealedWard,
                                              bool& outCompleted, bool& outAccepted) {
    outRewardGil = 0;
    outSealedWard = false;
    outCompleted = false;
    outAccepted = false;
    ensureStoryLoaded();
    std::vector<CanonDialogLine> lines;
    if (!validQuest(questId)) {
        lines.push_back({ face, speaker,
            "\"The board is not yours yet. Walk the lit roads first - every price here is stated before it is paid.\"" });
        return lines;
    }
    const CanonQuestDef& def = kQuests[questId];
    const QuestScript& scr = gScripts[questId];
    const CanonQuestState st = s.quests[questId].state;
    const int progress = canonQuestProgress(s, questId);
    auto fallback = [&](const char* stage) {
        char buf[256];
        std::snprintf(buf, sizeof(buf), "\"%s - %s.\"", def.title, stage);
        lines.push_back({ face, speaker, buf });
    };

    if (st == CQS_DONE) {
        if (!scr.done.empty()) pushScriptLine(lines, face, speaker, scr.done, progress);
        else fallback("entered in figures");
    } else if (st == CQS_READY) {
        canonQuestComplete(s, questId, outSealedWard);
        outRewardGil = def.rewardGil;
        outCompleted = true;
        if (scr.ready.empty()) fallback("figures received");
        for (const std::string& t : scr.ready) pushScriptLine(lines, face, speaker, t, progress);
        for (auto& nl : canonStoryNextOpening(s, questId, face, speaker)) lines.push_back(nl);
    } else if (st == CQS_ACTIVE) {
        if (scr.progress.empty()) fallback("counted so far");
        for (const std::string& t : scr.progress) pushScriptLine(lines, face, speaker, t, progress);
        if (!targetHint.empty())
            lines.push_back({ face, speaker, "\"" + targetHint + "\"" });
    } else if (canonQuestAcceptable(s, questId)) {
        canonQuestAccept(s, questId);
        outAccepted = (s.quests[questId].state == CQS_ACTIVE);
        if (questId == CQ_LAMP_WATCH)
            for (const std::string& t : gPrologueLines) lines.push_back({ face, speaker, t });
        if (scr.offer.empty()) fallback(def.road);
        for (const std::string& t : scr.offer) pushScriptLine(lines, face, speaker, t, progress);
        if (!targetHint.empty())
            lines.push_back({ face, speaker, "\"" + targetHint + "\"" });
    } else {
        lines.push_back({ face, speaker,
            "\"The board is not yours yet. Walk the lit roads first - every price here is stated before it is paid.\"" });
    }
    return lines;
}

std::vector<CanonDialogLine> canonTempleDialog(CanonState& s, int face,
                                               const std::string& speaker,
                                               int& outRewardGil, bool& outCompleted,
                                               int& outQuestId) {
    outRewardGil = 0;
    outCompleted = false;
    outQuestId = -1;
    ensureStoryLoaded();
    std::vector<CanonDialogLine> lines;

    if (s.quests[CQ_ASSESSMENT].state == CQS_READY) {
        bool sealed = false;
        canonQuestComplete(s, CQ_ASSESSMENT, sealed);
        outRewardGil = kQuests[CQ_ASSESSMENT].rewardGil;
        outCompleted = true;
        outQuestId = CQ_ASSESSMENT;
        for (const std::string& t : gTemple.assessmentReady)
            lines.push_back({ face, speaker, t });
        for (auto& nl : canonStoryNextOpening(s, CQ_ASSESSMENT, face, speaker)) lines.push_back(nl);
    } else if (s.quests[CQ_SIXTY_SECOND_LAMP].state == CQS_READY) {
        bool sealed = false;
        canonQuestComplete(s, CQ_SIXTY_SECOND_LAMP, sealed);
        outRewardGil = kQuests[CQ_SIXTY_SECOND_LAMP].rewardGil;
        outCompleted = true;
        outQuestId = CQ_SIXTY_SECOND_LAMP;
        for (const std::string& t : gTemple.sixtyReady)
            lines.push_back({ face, speaker, t });
        for (auto& nl : canonStoryNextOpening(s, CQ_SIXTY_SECOND_LAMP, face, speaker)) lines.push_back(nl);
    } else if (s.quests[CQ_SIXTY_SECOND_LAMP].state == CQS_DONE) {
        for (const std::string& t : gEpilogueLines) lines.push_back({ face, speaker, t });
        pushHealLine(lines, face, speaker);
    } else if (s.quests[CQ_ASSESSMENT].state == CQS_ACTIVE) {
        const int prog = canonQuestProgress(s, CQ_ASSESSMENT);
        if (gTemple.assessmentActive.empty()) {
            char buf[256];
            std::snprintf(buf, sizeof(buf),
                "\"The inquiry wants figures: %d of 3 grey flames leaning west. Harbours and ruins on the west shore - figures only.\"",
                prog);
            lines.push_back({ face, speaker, buf });
        }
        for (const std::string& t : gTemple.assessmentActive)
            pushScriptLine(lines, face, speaker, t, prog);
        pushHealLine(lines, face, speaker);
    } else if (s.quests[CQ_SIXTY_SECOND_LAMP].state == CQS_OFFERED ||
               s.quests[CQ_SIXTY_SECOND_LAMP].state == CQS_LOCKED) {
        // The temple book posts the last commission itself: accept it here.
        if (!canonQuestAcceptable(s, CQ_SIXTY_SECOND_LAMP)) return lines;
        outQuestId = CQ_SIXTY_SECOND_LAMP;
        canonQuestAccept(s, CQ_SIXTY_SECOND_LAMP);
        for (const std::string& t : gScripts[CQ_SIXTY_SECOND_LAMP].offer)
            pushScriptLine(lines, face, speaker, t, 0);
    } else if (s.quests[CQ_SIXTY_SECOND_LAMP].state == CQS_ACTIVE) {
        const int progress = canonQuestProgress(s, CQ_SIXTY_SECOND_LAMP);
        for (const std::string& t : gScripts[CQ_SIXTY_SECOND_LAMP].progress)
            pushScriptLine(lines, face, speaker, t, progress);
        pushHealLine(lines, face, speaker);
    }
    return lines;
}

// ------------------------------------------------------------------ places
const CanonPlaceDef* canonPlaceForName(const std::string& name) {
    if (name.empty()) return nullptr;
    for (const auto& p : kPlaces) if (name == p.fixedName) return &p;
    return nullptr;
}

const CanonPlaceDef* canonPlaceForSite(const OwSiteInfo& site) {
    if (const CanonPlaceDef* p = canonPlaceForName(site.name)) return p;
    if (site.isStartTown) return nullptr;
    const bool west = site.tx < 0;
    switch (site.type) {
        case OWS_HARBOR:
            return west ? &kOverlayPlaces[1] : &kOverlayPlaces[12];
        case OWS_CITY:
            return west ? &kOverlayPlaces[0] : &kOverlayPlaces[11];
        case OWS_TOWN:
            return west ? &kOverlayPlaces[2] : &kOverlayPlaces[13];
        case OWS_RUINS:
            if (west) return siteDanger(nullptr, site.tx, site.ty) >= 5 ? &kOverlayPlaces[8] : &kOverlayPlaces[7];
            return siteDanger(nullptr, site.tx, site.ty) >= 4 ? &kOverlayPlaces[18] : &kOverlayPlaces[19];
        case OWS_TEMPLE:
            return west ? &kOverlayPlaces[9] : &kOverlayPlaces[16];
        case OWS_TOWER:
            return west ? &kOverlayPlaces[10] : &kOverlayPlaces[14];
        case OWS_CASTLE:
            return west ? &kOverlayPlaces[3] : &kOverlayPlaces[14];
        case OWS_CAVE:
            if (site.climate == OWC_SNOW) return west ? &kOverlayPlaces[20] : &kOverlayPlaces[19];
            if (site.climate == OWC_SAND) return west ? &kOverlayPlaces[7] : &kOverlayPlaces[19];
            return west ? &kOverlayPlaces[21] : &kOverlayPlaces[15];
        case OWS_HOT_SPRING:
            return west ? &kOverlayPlaces[4] : &kOverlayPlaces[16];
        case OWS_MANSION:
            return west ? &kOverlayPlaces[21] : &kOverlayPlaces[17];
        case OWS_HAMLET:
            return west ? &kOverlayPlaces[4] : &kOverlayPlaces[16];
        default:
            return nullptr;
    }
}

std::string canonKindLineForSite(const OwSiteInfo& site) {
    if (const CanonPlaceDef* p = canonPlaceForSite(site)) return p->kindLine;
    if (site.isStartTown) return "Elmswick Paddock — where the census road begins.";
    return "An unsurveyed road of the combined shores.";
}

const char* canonDungeonNameForSite(const OwSiteInfo& site, std::uint32_t /*seed*/) {
    if (site.isStartCavern || site.isBossCastle || site.isLocketSite || site.isTowerSite)
        return site.name.c_str();
    if (const CanonPlaceDef* p = canonPlaceForSite(site)) return p->atlasName;
    return site.name.c_str();
}

int canonGuardianForSite(const OwSiteInfo& site) {
    // EnemyKind indices (game.hpp): named canon guardians ride the existing
    // roster — flame dragon, magma golem, ruin golem, warlock, dread knight,
    // death fiend, bog horror (naga), shadow wolf, ghost, bone knight, cultist.
    if (const CanonPlaceDef* p = canonPlaceForName(site.name)) {
        const std::string n = p->fixedName;
        if (n == "Dragonspire Barrow") return EN_FLAME_DRAGON;
        if (n == "The Emberdeep Mines" || n == "The Embervein Deep Seal") return EN_MAGMA_GOLEM;
        if (n == "Ruins of Kharum") return EN_GOLEM;
        if (n == "The Hollow Tower" || n == "Third Drawer Vault") return EN_CULTIST;
        if (n == "Barrow of the Lantern Knights") return EN_DREAD_KNIGHT;
        if (n == "Velmora, the Mournstone Vault") return EN_DEATH_FIEND;
        if (n == "Sunken Temple of Vael" || n == "The Sunken Bell Depths" || n == "Hollow Quay") return EN_NAGA;
        if (n == "Eastern Ford") return EN_SHADOW_WOLF;
        if (n == "The Last Gate & Barrow Road") return EN_BONE_KNIGHT;
        return -1;
    }
    return -1;
}

// ------------------------------------------------------------------ visits
int canonRecordSiteVisit(CanonState& s, const OwSiteInfo& site, bool hasBoat, int* completedQuest) {
    if (completedQuest) *completedQuest = -1;
    const CanonPlaceDef* place = canonPlaceForSite(site);
    const int danger = siteDanger(place, site.tx, site.ty);
    const uint32_t h = owHash2(site.tx, site.ty, 0xCA401u) | 1u;
    const bool settlement = isSettlementLike(site.type);
    const std::string& nm = site.name;

    auto active = [&](int q) {
        return validQuest(q) && s.quests[q].state == CQS_ACTIVE;
    };
    auto tallyStep = [&](int q) {
        if (tallyAdd(s, q, h)) {
            s.quests[q].progress = std::min(tallyNeedFor(q), s.quests[q].progress + 1);
            refreshReady(s, q);
        }
    };

    if (active(CQ_LAMP_WATCH) && settlement) tallyStep(CQ_LAMP_WATCH);
    if (active(CQ_SOUTHERN_CONVOY) && settlement && (site.tx > 0 || site.ty > 0))
        tallyStep(CQ_SOUTHERN_CONVOY);
    if (active(CQ_WESTWARD_LAMPS) && site.type == OWS_HARBOR && hasBoat) tallyStep(CQ_WESTWARD_LAMPS);
    if (active(CQ_IRON_CROWN_ROAD) && site.type == OWS_RUINS &&
        (danger >= 4 || nm == "Velmora, the Mournstone Vault"))
        tallyStep(CQ_IRON_CROWN_ROAD);
    if (active(CQ_LANTERN_OF_MIRA) && site.type == OWS_TEMPLE) tallyStep(CQ_LANTERN_OF_MIRA);
    if (active(CQ_EMBERWATCH_CONVOY) && site.type == OWS_CITY && !site.isStartTown && danger >= 5)
        tallyStep(CQ_EMBERWATCH_CONVOY);
    if (active(CQ_A_NAME_NOT_SPENT) && site.type == OWS_TEMPLE &&
        s.quests[CQ_WESTWARD_LAMPS].state == CQS_DONE &&
        s.quests[CQ_LANTERN_OF_MIRA].state == CQS_DONE)
        tallyStep(CQ_A_NAME_NOT_SPENT);
    if (active(CQ_SIXTY_SECOND_LAMP) && site.type == OWS_RUINS &&
        (danger >= 6 || nm == "Dragonspire Barrow"))
        tallyStep(CQ_SIXTY_SECOND_LAMP);
    return 0; // rewards are paid by the giver's dialogue, not on the road
}

void canonRecordGreyFlame(CanonState& s) {
    if (!s.firstGreySeen) s.firstGreySeen = 1;
    if (validQuest(CQ_ASSESSMENT) && s.quests[CQ_ASSESSMENT].state == CQS_ACTIVE) {
        s.tallyGrey = std::min(3, s.tallyGrey + 1);
        refreshReady(s, CQ_ASSESSMENT);
    }
    canonSetFlag(s, CF_FIRST_GREY_WEST);
}

void canonRecordGreyFlameAt(CanonState& s, const OwSiteInfo& site) {
    if (!s.firstGreySeen) s.firstGreySeen = 1;
    const uint32_t h = owHash2(site.tx, site.ty, 0xCA401u) | 1u;
    const bool fresh = tallyAdd(s, CQ_ASSESSMENT, h);
    if (fresh && validQuest(CQ_ASSESSMENT) && s.quests[CQ_ASSESSMENT].state == CQS_ACTIVE) {
        s.tallyGrey = std::min(3, s.tallyGrey + 1);
        refreshReady(s, CQ_ASSESSMENT);
    }
    if (fresh) canonSetFlag(s, CF_FIRST_GREY_WEST);
}

// ------------------------------------------------------------------ target search
namespace {
bool questTargetMatches(int questId, const OwSiteInfo& s, const CanonPlaceDef* place) {
    const int danger = siteDanger(place, s.tx, s.ty);
    const std::string& nm = s.name;
    auto named = [&](const char* a) { return nm == a; };
    switch (questId) {
        case CQ_LAMP_WATCH: return isSettlementLike(s.type);
        case CQ_SOUTHERN_CONVOY: return isSettlementLike(s.type) && (s.tx > 0 || s.ty > 0);
        case CQ_WESTWARD_LAMPS: return s.type == OWS_HARBOR;
        case CQ_IRON_CROWN_ROAD:
            return s.type == OWS_RUINS && (danger >= 4 || named("Velmora, the Mournstone Vault"));
        case CQ_LANTERN_OF_MIRA:
            return s.type == OWS_TEMPLE && (named("The Lamp Shore") || named("Mirrormere") || s.tx >= 0);
        case CQ_EMBERWATCH_CONVOY:
            return s.type == OWS_CITY && !s.isStartTown && (danger >= 5 || named("Emberwatch"));
        case CQ_ASSESSMENT: return s.type == OWS_TEMPLE;
        case CQ_A_NAME_NOT_SPENT: return s.type == OWS_TEMPLE;
        case CQ_SIXTY_SECOND_LAMP:
            return s.type == OWS_RUINS && (danger >= 6 || named("Dragonspire Barrow"));
        default: return false;
    }
}
long long questScore(int questId, const OwSiteInfo& s, int fromX, int fromY,
                     const CanonPlaceDef* place) {
    const long long dx = (long long)s.tx - fromX;
    const long long dy = (long long)s.ty - fromY;
    long long score = dx * dx + dy * dy;
    const bool westQuest = questId == CQ_LAMP_WATCH || questId == CQ_EMBERWATCH_CONVOY ||
                           questId == CQ_ASSESSMENT || questId == CQ_SIXTY_SECOND_LAMP;
    if (westQuest && s.tx < fromX) score -= score / 8;
    if (questId == CQ_SOUTHERN_CONVOY && s.ty <= fromY) score += 400000LL;
    if (questId == CQ_ASSESSMENT && s.tx >= fromX) score += 120000LL;
    (void)place;
    return score;
}
} // namespace

bool canonFindTargetSite(std::uint32_t seed, int fromX, int fromY, int questId,
                         int& outX, int& outY, std::string& outName) {
    if (!validQuest(questId)) return false;
    static const int kRadii[] = { 160, 320, 640, 1120 };
    for (int radius : kRadii) {
        std::vector<OwSiteInfo> sites;
        bool complete = false;
        owSitesInRectCached(seed, fromX - radius, fromY - radius,
                            fromX + radius, fromY + radius, sites, &complete);
        const OwSiteInfo* bestPtr = nullptr;
        const CanonPlaceDef* bestPlace = nullptr;
        long long bestScore = LLONG_MAX;
        for (const OwSiteInfo& s : sites) {
            const CanonPlaceDef* place = canonPlaceForSite(s);
            if (!questTargetMatches(questId, s, place)) continue;
            long long score = questScore(questId, s, fromX, fromY, place);
            if (place && place->handPlaced) score -= score / 3; // prefer the named places
            if (!bestPtr || score < bestScore) { bestPtr = &s; bestPlace = place; bestScore = score; }
        }
        if (bestPtr) {
            outX = bestPtr->tx; outY = bestPtr->ty;
            outName = bestPtr->name;
            if (outName.empty() && bestPlace) outName = bestPlace->atlasName;
            if (outName.empty()) outName = canonDungeonNameForSite(*bestPtr, seed);
            return true;
        }
        if (complete && radius == kRadii[3]) break;
    }
    return false;
}

// ------------------------------------------------------------------ economy
double canonPriceFactorForSite(const CanonState& s, const OwSiteInfo& site) {
    double f = 1.0;
    const CanonPlaceDef* place = canonPlaceForSite(site);
    if (place) {
        if (place->fixedName && std::string(place->fixedName) == "Emberwatch") f += 0.25;
        else if (place->fixedName && std::string(place->fixedName) == "Aurenhold") f -= 0.10;
        else if (place->fixedName && std::string(place->fixedName) == "Gullhaven") f -= 0.05;
        else if (place->fixedName && std::string(place->fixedName) == "Alderhelm") f -= 0.05;
        else if (place->fixedName && std::string(place->fixedName) == "Stormhaven") f += 0.05;
    }
    if (site.type == OWS_HARBOR) f -= 0.05;
    if (owDangerTier(site.tx, site.ty) >= 5) f += 0.15;
    // Standing buys goodwill: a trusted tally-keeper is charged less.
    const int goodwill = std::max(canonStanding(s, CFAC_LANTERN_ORDER),
                                  canonStanding(s, CFAC_HALL_OF_THE_SUN));
    if (goodwill > 0) f -= std::min(0.15, goodwill * 0.004);
    if (canonStanding(s, CFAC_NIGHTSCALE) < -20) f += 0.10; // the Hand remembers refusals
    return std::max(0.60, std::min(1.80, f));
}

int canonInnCostForSite(const OwSiteInfo& site) {
    if (site.isStartTown) return 20;
    int cost = 20;
    switch (site.type) {
        case OWS_HAMLET: cost = 15; break;
        case OWS_TOWN: cost = 25; break;
        case OWS_CITY: cost = 45; break;
        case OWS_CASTLE: cost = 40; break;
        case OWS_HARBOR: cost = 30; break;
        case OWS_CAMP: cost = 12; break;
        default: cost = 20; break;
    }
    const CanonPlaceDef* place = canonPlaceForSite(site);
    if (place && place->fixedName) {
        const std::string n = place->fixedName;
        if (n == "Aurenhold" || n == "Alderhelm") cost = 55;
        else if (n == "Emberwatch") cost = 60;
        else if (n == "Gullhaven" || n == "Stormhaven") cost = 40;
        else if (n == "The Lamp Shore") cost = 10;      // straw pallets, names at the threshold
        else if (n == "Hollow Quay") cost = 15;         // no licensed inn; quay sheds
        else if (n == "Barrowgate") cost = 18;          // watch beds
    } else {
        if (site.climate == OWC_SNOW) cost += 10;
        else if (site.climate == OWC_SAND) cost += 5;
        const int danger = owDangerTier(site.tx, site.ty);
        if (danger > 1) cost += (danger - 1) * 3;
    }
    return std::max(8, cost);
}

int canonShopPriceForSite(const CanonState& s, const OwSiteInfo& site, int basePrice, bool /*forge*/) {
    if (basePrice <= 0) return basePrice;
    const double f = canonPriceFactorForSite(s, site);
    return std::max(1, (int)(basePrice * f + 0.5));
}

// ------------------------------------------------------------------ save chunk
bool canonPackChunk(const CanonState& s, CanonSaveChunk& out) {
    out = CanonSaveChunk{};
    out.state = s;
    out.magic = kChunkMagic;
    out.payloadBytes = (uint32_t)sizeof(s);
    CanonState copy = s;
    out.checksum = fnv1a(&copy, sizeof(copy));
    return true;
}

bool canonUnpackChunk(const CanonSaveChunk& in, CanonState& out) {
    if (in.magic != kChunkMagic) return false;
    if (in.payloadBytes != (uint32_t)sizeof(CanonState)) return false;
    CanonState copy = in.state;
    if (fnv1a(&copy, sizeof(copy)) != in.checksum) return false;
    out = in.state;
    // Clamp anything a hostile/corrupt blob smuggled into the fields.
    for (int i = 0; i < CFAC_FACTION_COUNT; ++i)
        out.faction[i] = clampStanding(out.faction[i]);
    for (int i = 0; i < CQ_COUNT; ++i) {
        if (out.quests[i].state < CQS_LOCKED || out.quests[i].state > CQS_DONE)
            out.quests[i].state = CQS_LOCKED;
        if (out.quests[i].progress < 0) out.quests[i].progress = 0;
    }
    out.tallyGrey = std::max(0, std::min(3, out.tallyGrey));
    return true;
}

} // namespace apfa
