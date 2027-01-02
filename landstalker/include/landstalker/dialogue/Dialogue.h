#ifndef _DIALOGUE_H_
#define _DIALOGUE_H_

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace Landstalker {

// The game's dialogue scripts, as data: one script system for talk, signs, shops, cutscene
// dialogue and the item post-use messages (code/script/<lang>/..., assets_packed/script/script.bin,
// the interpreter in code/scripthandling). The archive's dialogue/ folder (docs/assets_format.md):
//
//   dialogue/script.yaml            the Script word blob, one entry per word (a ScriptID is a word index)
//   dialogue/characters.yaml        CharacterScriptTable (Table) and the character functions (Functions)
//   dialogue/cutscene_dialogue.yaml CutsceneScriptTable and the cutscene-dialogue functions
//   dialogue/shops.yaml             ShopScript (Shops), its functions (ShopFunctions), ShopSpecialItemsScript
//                                   (SpecialItems) and theirs (SpecialItemFunctions)
//   dialogue/progress.yaml          GetFlagProgress's flag lists
//   dialogue/rules.yaml             the interpreter's values (the string base, the special actions, the
//                                   Yes/No prompt, the speaker name, the church, the debug error scripts,
//                                   the textbox's block-copy wait)
//   strings/item_articles.yaml      FR and DE's item articles (no file elsewhere)
//
// Functions are flat, in code order, one list per code module: a function is the code from one
// label to the next; one whose last statement doesn't end it names the next function in FallsInto.
// Names are generated from the tables (Character<NNN>, Dialogue<HHH>, Shop<room>_<Event>,
// ShopItem<NN>_<Event>; other blocks <owner>_<k>, numbered in code order), the same whether read
// from a ROM or a disassembly. DialogueCode.h reads it from a release's code and writes it back.
namespace Dialogue {

constexpr const char* FOLDER = "dialogue";
constexpr const char* SCRIPT_FILE = "dialogue/script.yaml";
constexpr const char* CHARACTERS_FILE = "dialogue/characters.yaml";
constexpr const char* CUTSCENES_FILE = "dialogue/cutscene_dialogue.yaml";
constexpr const char* SHOPS_FILE = "dialogue/shops.yaml";
constexpr const char* PROGRESS_FILE = "dialogue/progress.yaml";
constexpr const char* RULES_FILE = "dialogue/rules.yaml";
constexpr const char* ARTICLES_FILE = "strings/item_articles.yaml";

// The builtin routines a ScriptJump may name besides the functions (the engine's own: matched by
// their code, never written)
constexpr const char* CLEAR_TEXTBOX = "ClearTextbox";
constexpr const char* GAIN_ITEM = "GainItem";

// A word's argument holds 10 bits; $3FF means "the value at the address in the next long", which
// no release uses and this library refuses rather than models
constexpr uint16_t INDIRECT_ARGUMENT = 0x3FF;
// Arguments from here are the special characters (actions 0-3, 6) or ActionPointerList (action 5)
constexpr uint16_t SPECIAL_BASE = 1000;
// The number of article forms FR and DE's price messages and ByArticle tables hold (GetItemArticle's
// 0, 2, 4, 6, 8: vowel, feminine, masculine, plural, none)
constexpr int ARTICLE_FORMS = 5;

// One word of the Script blob (ProcessScriptWord): bit 15 a string (13 bits + StringsBegin), else
// action bits 12-10 with a 10-bit argument; bit 14 clears the textbox after the word, bit 13 ends
// the script.
struct Word
{
    enum class Kind : uint8_t
    {
        STRING,       // String: n (the absolute main-string id)
        LOAD_ITEM,    // LoadItem: n, Slot: k (actions 0-3: the text-item slot k, 0-based; n < 1000)
        LOAD_SPECIAL, // LoadGlobalChar: n, Slot: k (n = argument - 1000)
        NUMBER,       // LoadNumber: n (action 4)
        SET_FLAG,     // SetFlag: f (action 5, f < 1000)
        SPECIAL,      // GiveItem (1000), GiveMoney (1001), PlayBGM: 0 / 1 (1002 / 1003), Special: n (others)
        SPEAKER,      // SetSpeaker: c (action 6, c < 1000)
        SPECIAL_SPEAKER, // SetGlobalSpeaker: c (c = argument - 1000)
        CUTSCENE,     // Cutscene: n (action 7: queues CSA n; does not stop the script)
    };
    Kind kind = Kind::STRING;
    uint16_t value = 0; // STRING: the absolute string id; SPECIAL: the argument (1000+); the others as above
    uint8_t slot = 0;   // LOAD_ITEM LOAD_SPECIAL
    bool clear = false;
    bool end = false;

    bool operator==(const Word&) const = default;
};

// The word as the ROM holds it; nullopt (why set) if it can't be one (a string outside
// [strings_begin, strings_begin + $1FFF], an argument past $3FE)
std::optional<uint16_t> EncodeWord(const Word& word, uint16_t strings_begin, std::string* why = nullptr);
// nullopt (why set) for the $3FF argument
std::optional<Word> DecodeWord(uint16_t bits, uint16_t strings_begin, std::string* why = nullptr);

// What a table word or an action operand runs: a run of the blob (ScriptID: the word index) or a
// function (Jump: its name, or a builtin)
struct Action
{
    enum class Kind : uint8_t { SCRIPT, JUMP };
    Kind kind = Kind::SCRIPT;
    uint16_t script = 0;
    std::string function;

    bool operator==(const Action&) const = default;
    static Action Script(uint16_t id) { Action a; a.script = id; return a; }
    static Action Jump(const std::string& name) { Action a; a.kind = Kind::JUMP; a.function = name; return a; }
};

// A statement's value: a number, a local (d0, set by a Let before a fall-through or a branch), the
// text-item slot (g_TextItemSlotN), a byte of the special record ($nn(a0)), the shop item's price
// (d1 after Price), the numeric text variable (g_PrintNumericDwordValue), or all the gold (GetGold)
struct Operand
{
    enum class Kind : uint8_t { NUMBER, LOCAL, TEXT_ITEM, RECORD, PRICE, NUMBER_VARIABLE, ALL_GOLD };
    Kind kind = Kind::NUMBER;
    int64_t value = 0;  // NUMBER; TEXT_ITEM: the slot; RECORD: the byte's offset
    std::string local;  // LOCAL

    bool operator==(const Operand&) const = default;
    static Operand Number(int64_t v) { Operand o; o.value = v; return o; }
    static Operand Local(const std::string& name) { Operand o; o.kind = Kind::LOCAL; o.local = name; return o; }
};

// A test an If branches on (the Conditions vocabulary's spelling)
struct Test
{
    enum class Kind : uint8_t
    {
        FLAG,       // flags: {set: [f]} / {clear: [f]} (TestFlagBit)
        ITEM,       // item: {id: i, carried: bool} (CheckIfItemIsOwned)
        ROOM_FOR,   // item: {id: i, room_for: bool} (GetRemainingItemAllowedCount: below the item's maximum)
        STATUS,     // player: {status: {any_bits: m}} / not: (TestPlayerStatus)
        FLAG_WORD,  // not: {flag_number: {word: w, value: {min: n}}}: the signed word at g_Flags + w is below n
    };
    Kind kind = Kind::FLAG;
    bool holds = true;    // FLAG: set (true) / clear; ITEM: carried; ROOM_FOR; STATUS: any bit (true) / none
    Operand operand;      // the flag, item or mask
    int64_t word = 0;     // FLAG_WORD
    int64_t min = 0;      // FLAG_WORD

    bool operator==(const Test&) const = default;
};

// HandleProgressDependentDialogue's record: the action of the last record whose threshold is at most
// the quest's progress byte
struct ProgressRecord
{
    uint8_t quest = 0;
    uint8_t progress = 0;
    Action action;

    bool operator==(const ProgressRecord&) const = default;
};

struct Statement
{
    enum class Kind : uint8_t
    {
        ACTION,          // Action: action (trap #1)
        QUESTION,        // Question: {Prompt, OnYes, OnNo} (HandleYesNoPrompt)
        SET_FLAG_ONCE,   // SetFlag: {Flag, OnClear, OnSet} (SetFlagBitOnTalking: sets the flag the first time)
        CHECK_FLAG,      // CheckFlag: {Flag, OnClear, OnSet} (CheckFlagAndDisplayMessage)
        PROGRESS,        // ProgressDependent: [records] (ends the function)
        PLAY_SOUND,      // PlaySound: n (trap #0)
        RECORD_ACTION,   // CustomItemAction: offset (trap #2: the special record's word at the offset)
        SLEEP,           // Sleep: n (ScriptSleep)
        PRICE_MESSAGE,   // DisplayPriceMessage: action, or [5 actions] (FR, DE: by article; ends the function)
        SHOP,            // Shop: {OnSalePrompt, OnSaleConfirm, OnNoMoney, OnSaleDecline} (HandleShopInteraction; ends)
        CHURCH,          // Church: {NormalPriest, SkeletonPriest} (HandleChurchInteraction)
        BRANCH,          // Branch: L
        RETURN,          // Return
        IF,              // If: {Test, Goto: L}
        ASK,             // Ask, Ask: {IfNo: L}, Ask: {IfYes: L} (GetYesNoAnswer)
        ANSWER,          // Answer: yes | no | {local: x} (g_YesNoPromptResult)
        SET_FLAG,        // Do: [{set_flag: f}] (SetFlagBit)
        QUEUE_CUTSCENE,  // QueueCutscene: n (g_PendingCutsceneAction)
        LET,             // Let: {name: value | yes | no} (d0)
        CALL,            // Call: {Function: L, IfFalse: X} (bsr.s L; beq.s X: the Z flag L returns with)
        REMOVE_GOLD,     // RemoveGold: {Amount, IfShort: L | IfPaid: L} (no branch: the gold is taken if there's enough)
        TAKE_ITEM,       // TakeItem: i (CheckAndConsumeItem: one less if any; i is the d0 the test before it loaded)
        SET_NUMBER,      // SetNumber: n (g_PrintNumericDwordValue)
        RANDOM_ACTION,   // RandomAction: [actions] (GenerateRandomNumber(count), the action at that index)
        RESTORE_BGM,     // RestoreBGM (waits for the music channel)
        RESTART_BGM,     // RestartBGM
        CLEAR_TEXTBOX,   // ClearTextbox
        PRICE,           // Price (GetItemShopSellPrice: text slot 1 = the item, the number = the price)
        SHOP_ITEM_TEXT,  // ShopItemText: k (the shop item into text slot k)
        BY_ARTICLE,      // ByArticle: [5 actions] (FR, DE: the action for the shop item's article)
        NO_MONEY,        // NoMoney: on | off (NoMoneyEffect / RestoreFromNoMoneyEffect)
        REMOVE_STATUS,   // RemoveStatus: m | {record: o} (RemoveStatus, the HUD refreshed)
        CONSUME_SHOP_ITEM, // ConsumeShopItem (g_ShopItemId = $FF)
        FADE,            // Fade: {out: black} | {in: black}
        CURE_PALETTE,    // CurePalette
        ISLAND_MAP,      // IslandMap: n (the map screen, then the room reloaded)
        SPELLBOOK,       // SpellbookEffect
        SAVE_GAME,       // SaveGame
        END_GAME,        // EndGame (ends the function: the game restarts)
        SAVE,            // Save: [registers] (pushed; no effect but the code's)
        RESTORE,         // Restore: [registers]
    };
    Kind kind = Kind::RETURN;
    std::vector<Action> actions;          // the actions, in the YAML's order (CHECK_FLAG: OnClear, OnSet)
    std::vector<ProgressRecord> progress; // PROGRESS
    Operand operand;                      // the flag, sound, offset, frames, amount, item, number, mask, cutscene,
                                          // the map; LET: its value; ANSWER: its local
    Test test;                            // IF
    std::string label;                    // BRANCH IF CALL; ASK REMOVE_GOLD: the branch (empty: none)
    std::string label2;                   // CALL: IfFalse
    bool flag = false;                    // ASK: IfYes (else IfNo); REMOVE_GOLD: IfPaid (else IfShort); ANSWER:
                                          // yes (without a local); NO_MONEY: on; FADE: in (else out); LET: a yes/no
    std::string name;                     // LET: the local
    uint16_t registers = 0;               // SAVE RESTORE: d0-d7 bits 0-7, a0-a7 bits 8-15

    bool operator==(const Statement&) const = default;
    // Whether the code after it never runs (Return, Branch, ProgressDependent, DisplayPriceMessage,
    // Shop, EndGame)
    bool Ends() const;
};

// Code the library can't read as statements: a ROM's bytes or a disassembly's text, kept to be
// written back where it was read. The engine refuses it.
struct Raw
{
    std::optional<std::vector<uint8_t>> bytes;
    std::optional<std::string> text;
    std::string reason;

    bool operator==(const Raw&) const = default;
};

struct Function
{
    std::string name;
    std::vector<Statement> statements;
    std::string falls_into; // the next function, when the last statement doesn't end this one
    std::optional<Raw> raw;

    bool operator==(const Function&) const = default;
};

// ShopScript's record (keyed by g_OriginalRoom): the markups in sixteenths (price * markup >> 4)
// and five actions (each a word relative to the table's start)
struct Shop
{
    int64_t room = 0;
    int64_t item_markup = 16;
    int64_t lifestock_markup = 16;
    Action on_enter, on_leave, on_pick_up, on_put_down, on_steal;

    bool operator==(const Shop&) const = default;
};

// A column of a special record past its head: an action (a word relative to the record's start) or
// data (a word the handler reads as bytes)
struct Column
{
    std::optional<Action> action;
    uint16_t data = 0;

    bool operator==(const Column&) const = default;
};

// ShopSpecialItemsScript's record: the first whose item is the shop item and whose room is
// g_OriginalRoom or any (nullopt: $FFFF) overrides the shop's pick-up, put-down and steal; its
// columns by byte offset (4 pick-up, 6 put-down, 8 steal, then those trap #2 names); its length
// is the last column's end
struct SpecialItem
{
    int64_t item = 0;
    std::optional<int64_t> room;
    std::map<int64_t, Column> columns;

    bool operator==(const SpecialItem&) const = default;
};
constexpr int64_t PICK_UP_COLUMN = 4;
constexpr int64_t PUT_DOWN_COLUMN = 6;
constexpr int64_t STEAL_COLUMN = 8;
constexpr int64_t SPECIAL_HEAD_SIZE = 4;

// GetFlagProgress's lists: per quest (its g_GameFlagProgress byte), {flag, value} records in code
// order; the first whose flag is set gives the byte's value (none: 0)
struct ProgressFlag
{
    int64_t flag = 0;
    int64_t progress = 0;

    bool operator==(const ProgressFlag&) const = default;
};
struct Quest
{
    int64_t quest = 0;
    std::vector<ProgressFlag> flags;

    bool operator==(const Quest&) const = default;
};

// ActionPointerList's routines (script action 5, arguments 1000 + index)
struct SpecialAction
{
    enum class Kind : uint8_t
    {
        RECEIVE_ITEM, // ReceiveItem: {Sound, String} or {Sound, FoundString: form} (FR, DE: GetItemFoundString)
        RECEIVE_GOLD, // ReceiveGold: {Sound, String}
        PLAY_MUSIC,   // PlayMusic: n
    };
    Kind kind = Kind::PLAY_MUSIC;
    int64_t sound = 0;                  // RECEIVE_ITEM RECEIVE_GOLD: the jingle; PLAY_MUSIC: the track
    int64_t string = 0;                 // RECEIVE_ITEM RECEIVE_GOLD: the main string (without found_string)
    std::optional<int64_t> found_string; // RECEIVE_ITEM (FR, DE): GetItemFoundString's form

    bool operator==(const SpecialAction&) const = default;
};

// YesNoPrompt's layout and sound (text/textprompts.asm)
struct YesNo
{
    int64_t yes_string = 0, no_string = 1;   // printed instantly
    int64_t yes_x = 0x50, no_x = 0xA0;       // g_TextCursorX for each
    int64_t cursor_yes_x = 0xD0, cursor_no_x = 0x120; // the arrow's screen X
    int64_t cursor_y = 0x124;                // added to the text line's Y
    int64_t cursor_size = 5;                 // the arrow sprite's size byte
    int64_t cursor_tile = 0xE524;            // and its tile word (priority, palette, tile)
    int64_t blink_step = 8;                  // added to the blink byte each frame (bit 7: off)
    int64_t confirm_sound = 0x68;

    bool operator==(const YesNo&) const = default;
};

// HandleSpeakerName (text/stringprint.asm): JP and BETA print the name only; the others print it on
// a fresh line followed by the talk character; FR and DE also reset the cursor and the text items
struct SpeakerName
{
    bool newline = true;
    bool talk_mode = true;
    bool reset_items = false;

    bool operator==(const SpeakerName&) const = default;
};

// The debug "? ERROR" scripts (shown only while DebugModeEnable is 0): GetDialogueForRoom's (no list
// for the room), LoadNextCharacterFromRoomTbl's (no slot for the character), GetSpeakerCharacter's
// (no character for the slot), HandleProgressDependentDialogue's (no record), FindShopOrError's (no
// ShopScript record for the room)
struct ErrorScripts
{
    uint16_t room = 0, slot = 0, speaker = 0, progress = 0, shop = 0;

    bool operator==(const ErrorScripts&) const = default;
};

// The shop's no-money set piece's sounds (scripthandling/scriptfuncs_interpreter.asm): NoMoneyEffect's
// before the darkening (SND_Stop), RestoreFromNoMoneyEffect's after the brightening (the chest jingle,
// before RestartBGM)
struct NoMoney
{
    int64_t stop_sound = 0xFE;
    int64_t restore_sound = 0x05;

    bool operator==(const NoMoney&) const = default;
};

// SpellBook (scripthandling/script_visualfx.asm): the Destel church's set piece (ShopItem07_PutDown's
// SpellBook statement). It clears the first clear words of g_Buffer and builds the wave from word
// wave (lea g_Buffer+2*wave) in two _buildWaveTable runs from its table (_spellBookWave: the first
// run's d1-d7, the second's d5 and d7, the rest carried on); then saves the VDP state, ramps the
// palette up (pulse: _palAdd), scrolls the wave through the per-line H-scroll for frames frames
// (frame k: lines first_row to first_row + rows - 1 take words k to k + rows - 1, asr.w #shift, plus
// the base), ramps it back down (settle: _palSubToSaved) and restores the VDP state.
struct SpellBook
{
    // _buildWaveTable's registers: each entry (sin(sin(phase >> 8)) * amplitude) >> 8; phase steps by
    // step, which grows by step_growth; amplitude steps by amplitude_step, which grows by
    // amplitude_growth; count + 1 entries (dbf). Words as the table holds them.
    struct Run
    {
        int64_t phase = 0, step = 8, step_growth = 2, amplitude = 0x100, amplitude_step = 4, amplitude_growth = 0, count = 0x27F;
        bool operator==(const Run&) const = default;
    };
    // _palAdd's and _palSubToSaved's registers: d1's per-channel steps ($00BBGGRR, signed bytes), d2
    // the palette lines (a bit each), d3 the frames slept between steps (Sleep), d4 + 1 the steps
    struct Ramp
    {
        int64_t red = 1, green = 0, blue = 1, lines = 1, sleep = 1, steps = 8;
        bool operator==(const Ramp&) const = default;
    };
    int64_t clear = 1120;             // move.w #clear-1,d1 (dbf)
    int64_t wave = 160;               // lea (g_Buffer+2*wave).l,a0
    Run first;                        // the table's seven words
    int64_t second_amplitude_step = 0xFFF0, second_count = 0x9F; // its last two (movem.w (a1)+,d5/d7)
    Ramp pulse;
    int64_t frames = 960;             // move.w #frames-1,d1 (dbf)
    int64_t first_row = 24;           // lea (g_HorizontalScrollData+4*first_row).l,a2
    int64_t rows = 161;               // move.w #rows-1,d2 (dbf)
    int64_t shift = 8;                // asr.w #shift,d0
    Ramp settle;

    bool operator==(const SpellBook&) const = default;
};
// Why the code can't run the values (named; the YAML's keys), or nullopt: the wave's runs past the
// cleared words, the ripple reading past them, rows past the 256 H-scroll lines, a shift outside 1-8,
// steps outside 1-128, sleeps outside 0-127, lines outside 0-15, channel steps outside a signed byte,
// a count past its dbf word, a table word past a word
std::optional<std::string> SpellBookProblem(const SpellBook& s);

// CurePaletteEffect (scripthandling/script_visualfx.asm): the church cure's flash (the CurePalette
// statement). Three _palIterate runs on the same palette lines: two up (_palAdd), then one down to the
// colours it found (_palSubToSaved).
struct CurePalette
{
    // d1's per-channel steps ($00BBGGRR, signed bytes)
    struct Step
    {
        int64_t red = 0, green = 0, blue = 0;
        bool operator==(const Step&) const = default;
    };
    // d2 the palette lines (a bit each: 0 and 2), d3 the frames slept after each step (Sleep), d4 + 1
    // the steps of each run
    int64_t lines = 5, sleep = 1, steps = 8;
    Step first{ 0, 1, 2 }, second{ 2, 1, 1 }, settle{ 2, 2, 2 };

    bool operator==(const CurePalette&) const = default;
};
// Why the code can't run the values (named; the YAML's keys), or nullopt: steps outside 1-128, a sleep
// outside 0-127, lines outside 0-15, channel steps outside a signed byte
std::optional<std::string> CurePaletteProblem(const CurePalette& c);

struct Rules
{
    int64_t strings_begin = 0x4D;            // DisplayTextFromScriptWord's addi.w
    std::vector<SpecialAction> special_actions; // ActionPointerList, from 1000
    YesNo yes_no;
    SpeakerName speaker_name;
    int64_t skeleton_priest_sprite = 0x7B;   // HandleChurchInteraction's cmpi.b
    ErrorScripts error_scripts;
    bool textbox_waits_for_block_copies = true; // ClearTextboxTiles's g_PendingBlockCopies wait
    NoMoney no_money;
    SpellBook spell_book;
    CurePalette cure_palette;

    bool operator==(const Rules&) const = default;
};

struct DialogueData
{
    std::vector<Word> script;
    std::vector<Action> characters;          // CharacterScriptTable, by character id
    std::vector<Action> cutscenes;           // CutsceneScriptTable, by cutscene-dialogue id
    std::vector<Function> character_functions;
    std::vector<Function> cutscene_functions;
    std::vector<Shop> shops;                 // in table order
    std::vector<Function> shop_functions;
    std::vector<SpecialItem> special_items;  // in table order
    std::vector<Function> special_item_functions;
    std::vector<Quest> progress;
    Rules rules;
    std::vector<uint8_t> item_articles;      // by item (FR, DE); empty elsewhere
    // GetItemFoundString's and GetItemUseString's tables (FR, DE; empty elsewhere): the string index
    // added for each article form, by form / 2 (ItemFoundStringOffsets, ItemUseStringOffsets)
    std::vector<uint16_t> item_found_offsets;
    std::vector<uint16_t> item_use_offsets;

    bool operator==(const DialogueData&) const = default;

    // Every function, by name (the four lists')
    std::map<std::string, const Function*> FunctionsByName() const;
};

// The rooms by name (the archive's RoomNNN names)
struct RoomNames
{
    std::function<std::optional<std::string>(int64_t)> name;
    std::function<std::optional<int64_t>(const std::string&)> index;
    // Room%03d for rooms 0 to count - 1
    static RoomNames Numbered(int64_t count = 0x10000);
};

// Names for the comments the YAML carries (never read). Any may be empty.
struct Names
{
    RoomNames rooms;
    std::function<std::optional<std::string>(int64_t)> string;    // a main string's text
    std::function<std::optional<std::string>(int64_t)> character; // a character id's name
    std::function<std::optional<std::string>(int64_t)> special_character;
    std::function<std::optional<std::string>(int64_t)> flag;
    std::function<std::optional<std::string>(int64_t)> item;
    std::function<std::optional<std::string>(int64_t)> sound;
    static Names Default(const RoomNames& rooms);
};

// The archive's files, by path (the seven above), and back. AllFromYaml reads every file strictly
// (unknown, repeated or missing keys, wrong types, values out of range) and then Checks the whole;
// throws std::runtime_error naming the file, the line and the key path.
std::map<std::string, std::string> AllToYaml(const DialogueData& data, const Names& names);
DialogueData AllFromYaml(const std::map<std::string, std::string>& files, const RoomNames& rooms);

// Refuses (throws std::runtime_error, naming the function or entry) what the archive can't hold:
// a Jump, Branch, Goto, Call or FallsInto naming no function (FallsInto must name the next function
// in its list), a function that doesn't end and doesn't fall into the next one, a ScriptID past the
// blob or one whose run doesn't end in it, a string outside StringsBegin's range, a local read on a
// path with no Let for it, a Save not restored on a path that returns, a Called function that
// doesn't leave a result on every path, a TakeItem whose item isn't the item the test before it
// loaded, a special record's CustomItemAction offset or record byte past the record, a quest or
// progress past the eight bytes, duplicate names, a table entry or function with Raw code (allowed:
// the engine refuses it, Check doesn't)
// Messages start with the file and what in it ("dialogue/shops.yaml Shop015_Enter statement 2: ...").
void Check(const DialogueData& data);

// Information for archive_check: the cutscene-dialogue ids no CSA names, characters no room lists
// (from the callers' lists), the functions no table reaches
std::vector<std::string> Unreachable(const DialogueData& data);

// Whether any function holds Raw code (the engine refuses the archive): its file and name
// ("dialogue/characters.yaml Character022")
std::optional<std::string> FirstRaw(const DialogueData& data);

// The functions an entry reaches (through Jump, Branch, Goto, Call and FallsInto), in the order
// first reached
std::vector<std::string> Reach(const DialogueData& data, const Action& entry);

// The registers' names of a Save/Restore mask ("d0", "a5") and back
std::vector<std::string> RegisterNames(uint16_t mask);
std::optional<uint16_t> RegisterMask(const std::vector<std::string>& names);

} // namespace Dialogue
} // namespace Landstalker

#endif // _DIALOGUE_H_
