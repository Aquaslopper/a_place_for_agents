#pragma once
// ================================================================
// canon.hpp — the combined Alderich / Erathor setting layer.
//
// Two kingdoms across one western sea share one unbounded continent in
// this game. The Ward of the True Word governs the border between their
// doctrines: figures-only tallies may cross; a living royal name may
// never be spent at a wick — not Therion II, not Rowan, not Aldric.
// Each kingdom keeps its own gods, laws and prices; this layer wires
// that canon into the existing systems (hand-placed named sites via
// SitePlan.fixedName, town NPC/noticeboard dialogue, dungeon entry,
// encounter rolls, shop stock, inn pricing, journal) instead of
// overlaying names on procedural sites. Old-save compatibility is not
// required (beta): the CANO chunk is appended whole.
// ================================================================
#include <cstdint>
#include <string>
#include <vector>

#include "overworld_gen.hpp"

namespace apfa {

enum CanonQuest : int {
    CQ_LAMP_WATCH = 0,        // Erathor: tally three lit roads (entry)
    CQ_SOUTHERN_CONVOY,       // Alderich: carry the south road tally
    CQ_WESTWARD_LAMPS,        // Alderich: boat-borne figures west
    CQ_IRON_CROWN_ROAD,       // Alderich: the ruin holding the Iron Crown's road
    CQ_LANTERN_OF_MIRA,       // Alderich: temple of the Veil lamps
    CQ_EMBERWATCH_CONVOY,     // Erathor: the eight-day grain road
    CQ_ASSESSMENT,            // Erathor: Petra Vale's figures for the Flame-and-name inquiry
    CQ_A_NAME_NOT_SPENT,      // Ward: seal the figures-only article
    CQ_SIXTY_SECOND_LAMP,     // Erathor: the unbuilt lamp below the Barrow stair
    CQ_COUNT,                 // count sentinel (not a quest)
};

enum CanonQuestState : int {
    CQS_LOCKED = 0,           // not yet reachable (prerequisite unmet)
    CQS_OFFERED,              // pinned on a board / offered by a giver
    CQS_ACTIVE,               // accepted; objectives run
    CQS_READY,                // objectives met; return to the giver
    CQS_DONE,
};

enum CanonFlag : int {
    CF_WARD_SEALED = 0,       // Ward of the True Word sealed
    CF_FIGURES_ONLY,          // figures-only rule in force
    CF_NIGHTSCALE_REFUSED,    // escrow silver refused once
    CF_PAID_IN_KIND,          // a commission paid in kind worth more than coin
    CF_FIRST_GREY_WEST,       // a grey flame counted leaning west
    CF_OPEN_LETTER_READ,      // Alderich's open letter read at a board
    CF_NAME_NOT_SPENT,        // a name entered, bound — never spent
    CF_HOUR_BEHIND,           // the 61st lamp entered an hour behind
    CF_FLAG_COUNT,
};

enum CanonFaction : int {
    CFAC_LANTERN_ORDER = 0,   // Erathor: Temple of Aurel
    CFAC_REGREGENCY,
    CFAC_CASSIANS_PARTY,
    CFAC_IRONKIN,
    CFAC_THORNWOOD_WARDENS,   // shared name, two crowns' wardens
    CFAC_NIGHTSCALE,          // Alderich: the Faceless Hand
    CFAC_SANCTUM_OF_LIGHT,    // Alderich: Solvar's church
    CFAC_CIRCLE_OF_SPHERES,   // Alderich: the nine spheres
    CFAC_HALL_OF_THE_SUN,     // Alderich: the Crown
    CFAC_LAMPWRIGHTS,         // Alderich: Maren's kiln
    CFAC_IRON_BROTHERHOOD,
    CFAC_FACTION_COUNT,
};

struct CanonQuestDef {
    CanonQuest id = CQ_LAMP_WATCH;
    const char* title = "";
    const char* road = "";          // shore/road the commission belongs to
    const char* giver = "";         // person/office that posts it
    const char* goal = "";
    const char* priceLine = "";     // the stated price, in guilders-units
    int rewardGil = 0;
    int prerequisite = -1;          // CanonQuest id, or -1
    int faction = -1;               // CanonFaction credited on completion
    int factionDelta = 0;
    int tallyNeed = 0;              // settlement/harbour tallies (lamp watch)
    int dangerMin = 0;              // minimum danger tier for target sites
    OwSiteType targetType = OWS_HAMLET;
    bool needBoat = false;
    bool needTemple = false;
    bool needRuin = false;
};

struct CanonFactionDef {
    CanonFaction id = CFAC_LANTERN_ORDER;
    const char* name = "";
    const char* shore = "";         // "Erathor" | "Alderich" | "Both shores"
    const char* seat = "";
    const char* standsFor = "";
};

struct CanonQuestRun {
    CanonQuestState state = CQS_LOCKED;
    int progress = 0;
};

struct CanonState {
    CanonQuestRun quests[CQ_COUNT];
    int flags[CF_FLAG_COUNT] = {};
    int faction[CFAC_FACTION_COUNT] = {};   // -100..100 standing
    // one-line codex entries unlocked by play; journal renders them last
    int codexSeen = 0;
    int firstGreySeen = 0;
    // distinct site hashes counted toward tally quests (per quest, up to 4;
    // the assessment's grey-flame sightings reuse their own slot)
    uint32_t tallySite[CQ_COUNT][4] = {};
    int tallyGrey = 0;
};

void canonResetState(CanonState& s);
const CanonQuestDef& canonQuestDef(int questId);
const CanonFactionDef& canonFactionDef(int factionId);
int canonStanding(const CanonState& s, int factionId);
void canonAdjustFaction(CanonState& s, int factionId, int delta);

// ---- named places -------------------------------------------------
// Directional atlas: west leans Erathor, east/south-east Alderich.
struct CanonPlaceDef {
    const char* fixedName;          // matches SitePlan.fixedName / site.name
    const char* atlasName;          // display name when the overlay titles a delve
    const char* kindLine;           // one-line description for journal/board
    int shore;                      // 0 Erathor, 1 Alderich, 2 start-continent
    int dangerMin;                  // skulls, per canon dossier
    int hintTheme;                  // DunTheme for canon ruins, or -1 for default
    bool handPlaced;                // true when planned in overworld_gen
};

const CanonPlaceDef* canonPlaceForName(const std::string& name);
const CanonPlaceDef* canonPlaceForSite(const OwSiteInfo& site);
std::string canonKindLineForSite(const OwSiteInfo& site);

// ---- quest entry points (called from town/world/room code) --------
bool canonQuestAcceptable(const CanonState& s, int questId);
void canonQuestOffer(CanonState& s, int questId);            // LOCKED -> OFFERED
void canonQuestAccept(CanonState& s, int questId);           // OFFERED -> ACTIVE
bool canonQuestAdvance(CanonState& s, int questId, int by);  // progress + READY flip
void canonQuestComplete(CanonState& s, int questId, bool& outSealedWard);
int canonQuestProgress(const CanonState& s, int questId);
CanonQuestState canonQuestStateOf(const CanonState& s, int questId);
bool canonFlag(const CanonState& s, int flagId);
void canonSetFlag(CanonState& s, int flagId);

// One spoken line of canon dialogue. town.cpp/room.cpp convert these into
// the game's DialogLine type; the words themselves live here in canon.cpp.
struct CanonDialogLine {
    int face = -1;
    std::string speaker;
    std::string text;
};

// Builds the giver's staged dialogue for a commission (done / ready
// turn-in / active progress / offer / locked). Mutates quest state like
// talking does: accepting moves OFFERED->ACTIVE, a READY talk completes
// the quest (caller pays outRewardGil and logs via outCompleted).
std::vector<CanonDialogLine> canonGiverDialog(CanonState& s, int questId, int face,
                                              const std::string& speaker,
                                              const std::string& targetHint,
                                              int& outRewardGil, bool& outSealedWard,
                                              bool& outCompleted, bool& outAccepted);
// Temple turn-in dialogue for the Assessor's Figures and the
// Sixty-Second Lamp (ready turn-ins and active progress reminders).
// Empty when neither commission is in a temple-relevant state.
std::vector<CanonDialogLine> canonTempleDialog(CanonState& s, int face,
                                               const std::string& speaker,
                                               int& outRewardGil, bool& outCompleted,
                                               int& outQuestId);

// ---- the story campaign -------------------------------------------
// The nine commissions are chapters of one arc, in chain order:
// prologue (the Dimming) -> Lamp Watch -> Southern Convoy -> Westward
// Lamps -> Lantern of Mira -> Iron Crown Road -> Emberwatch Convoy ->
// Assessor's Figures -> A Name Not Spent -> Sixty-Second Lamp ->
// epilogue. Each chapter has authored narration (journal), an
// objective, and opening lines spoken at the previous chapter's
// turn-in. Nothing is fetched or assembled at runtime.
struct CanonStoryChapter {
    int quest = -1;               // CanonQuest id this chapter ends with
    std::string title;            // chapter title
    std::string narration;        // prose shown in the journal CANON tab
    std::string objective;        // one-line "what now" for the journal
    std::vector<std::string> opening; // lines spoken as the chapter begins
};

// Loads assets/story/canon_story.txt (the shipped game data file holding
// every canon word). Called lazily on first story/dialogue use; returns
// true when the file was found and parsed.
bool canonLoadStoryData();
bool canonLoadStoryData();

// Codex entries loaded from assets/story/canon_codex.txt: the combined
// Alderich + Erathor lore (chronicles, tales, geography, factions,
// bestiary, spells, ledgers) shown in the journal CANON tab after the
// nine commission rows. An entry with unlockQuest >= 0 appears only
// once that chapter is complete.
struct CanonCodexEntry {
    std::string title;
    std::string shore;    // "Alderich" | "Erathor" | "Both shores"
    std::string body;
    std::string source;   // lore file it was brought in from, e.g. "Erathor/stories/tale-008-the-hour-behind.md"
    int unlockQuest = -1; // CanonQuest id, or -1 = open from the start
};

int canonCodexTotal();                                     // all loaded entries
int canonCodexCount(const CanonState& s);                  // unlocked for this state
const CanonCodexEntry* canonCodexEntry(const CanonState& s, int unlockedIndex);


const CanonStoryChapter& canonStoryChapter(int questId);
int canonStoryCurrentQuest(const CanonState& s);  // chapter in progress, -1 when the story is complete
bool canonStoryComplete(const CanonState& s);
const char* canonStoryPrologue();
const char* canonStoryEpilogue();
std::string canonStoryProgressLine(const CanonState& s);
// Opening lines of the next chapter after `completedQuestId` (or the
// epilogue lines after the last chapter), spoken by `speaker`.
std::vector<CanonDialogLine> canonStoryNextOpening(const CanonState& s, int completedQuestId,
                                                   int face, const std::string& speaker);

// Records a visit; returns gil reward when a commission completes.
int canonRecordSiteVisit(CanonState& s, const OwSiteInfo& site, bool hasBoat, int* completedQuest);
void canonRecordGreyFlame(CanonState& s);                     // a west-leaning grey flame sighted
void canonRecordGreyFlameAt(CanonState& s, const OwSiteInfo& site); // distinct-site sighting

// Finds the best matching site for a quest from (fromX, fromY). Cached
// by caller; never call per-frame uncached (region gen is the cost).
bool canonFindTargetSite(std::uint32_t seed, int fromX, int fromY, int questId,
                         int& outX, int& outY, std::string& outName);

// ---- economy --------------------------------------------------------
double canonPriceFactorForSite(const CanonState& s, const OwSiteInfo& site);
int canonInnCostForSite(const OwSiteInfo& site);
int canonShopPriceForSite(const CanonState& s, const OwSiteInfo& site, int basePrice, bool forge);

// ---- dungeon/encounter flavour --------------------------------------
const char* canonDungeonNameForSite(const OwSiteInfo& site, std::uint32_t seed);
int canonGuardianForSite(const OwSiteInfo& site);   // EnemyKind-ish index, -1 = default pool

// ---- save chunk -----------------------------------------------------
struct CanonSaveChunk {
    uint32_t magic = 0;
    uint32_t checksum = 0;
    uint32_t payloadBytes = 0;
    CanonState state;
};
bool canonPackChunk(const CanonState& s, CanonSaveChunk& out);
bool canonUnpackChunk(const CanonSaveChunk& in, CanonState& out);

} // namespace apfa
