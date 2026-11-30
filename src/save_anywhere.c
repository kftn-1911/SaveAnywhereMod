// Save Anywhere for Majora's Mask: Recompiled
//
// Press a button combo at any time during gameplay to save. Loading that save puts Link back
// in the same scene and room, at the same spot and facing the same way.
//
// How it works:
// * The save is written with the game's own autosave function (into the owl save slot), so items,
//   flags, day and time are all stored exactly like a normal autosave.
// * The owl save area in flash is 0x4000 bytes, but the game only uses the first 0x3CA0. This mod
//   stores Link's position in that unused space (at SPOT_OFFSET). Autosaves made by the game also
//   get the position, so they become "exact spot" saves too.
// * On load, the position is put into the game's respawn data (the same mechanism used when you
//   fall into a pit), so the game loads the right room and spawns Link at that spot.

#include "modding.h"
#include "global.h"
#include "recomputils.h"
#include "recompconfig.h"
#include "overlays/gamestates/ovl_file_choose/z_file_select.h"

// Exported by Zelda 64: Recompiled itself (patches/autosaving.c).
RECOMP_IMPORT("*", void recomp_do_autosave(PlayState* play));
RECOMP_IMPORT("*", void recomp_show_autosave_icon(void));
RECOMP_IMPORT("*", void recomp_reset_autosave_timer(void));

#define SPOT_OFFSET 0x3F00 // Unused bytes in the owl save area (game data ends at 0x3CA0, area is 0x4000).
#define SPOT_MAGIC 0x53504F54 // "SPOT"
#define SPOT_VERSION 1

typedef struct {
    /* 0x00 */ u32 magic;
    /* 0x04 */ u32 version;
    /* 0x08 */ s32 entrance;
    /* 0x0C */ s32 day;
    /* 0x10 */ Vec3f pos;
    /* 0x1C */ s16 yaw;
    /* 0x1E */ s16 playerParams;
    /* 0x20 */ u16 time;
    /* 0x22 */ s16 sceneId;
    /* 0x24 */ u8 room;
    /* 0x25 */ u8 pad[3];
    /* 0x28 */ u32 check;
} SavedSpot; // size = 0x2C

_Static_assert(SPOT_OFFSET >= 0x3CA0, "spot data must be after the game's owl save data");
_Static_assert(SPOT_OFFSET + sizeof(SavedSpot) <= SAVE_BUFFER_SIZE, "spot data must fit in the save buffer");

// Last position where it's safe to put Link back (on solid, non-moving ground) in the current scene.
static SavedSpot sLastSpot;
static bool sHaveSpot = false;

// Position loaded from the save, waiting to be applied when gameplay starts.
static SavedSpot sPendingSpot;
static bool sPendingSpotValid = false;

static bool sComboWasHeld = false;

static u32 spot_checksum(const SavedSpot* spot) {
    const u8* bytes = (const u8*)spot;
    u32 sum = 0x1234567;
    for (u32 i = 0; i < offsetof(SavedSpot, check); i++) {
        sum = (sum * 31) + bytes[i];
    }
    return sum;
}

static u16 get_save_combo(void) {
    switch (recomp_get_config_u32("save_combo")) {
        default:
        case 0:
            return BTN_L | BTN_R;
        case 1:
            return BTN_L | BTN_DDOWN;
        case 2:
            return BTN_L | BTN_Z;
        case 3:
            return BTN_R | BTN_DUP;
    }
}

static void track_spot(PlayState* play, Player* player) {
    // Inside a grotto, use the spot just outside the grotto (the game stores it for leaving the grotto).
    // Grotto contents depend on data that isn't saved, so putting Link back inside one isn't reliable.
    if (play->sceneId == SCENE_KAKUSIANA) {
        RespawnData* exitData = &gSaveContext.respawn[RESPAWN_MODE_UNK_3];
        if ((exitData->entrance >> 9) == 0) {
            return;
        }
        sLastSpot.entrance = exitData->entrance;
        sLastSpot.sceneId = play->sceneId;
        sLastSpot.room = exitData->roomIndex;
        sLastSpot.pos = exitData->pos;
        sLastSpot.yaw = exitData->yaw;
        sLastSpot.playerParams = exitData->playerParams;
        sHaveSpot = true;
        return;
    }

    // Only remember spots on solid scene ground (not moving platforms, water, Epona, mid-air, etc).
    if (!(player->actor.bgCheckFlags & BGCHECKFLAG_GROUND)) {
        return;
    }
    if (player->actor.floorBgId != BGCHECK_SCENE) {
        return;
    }
    if (player->stateFlags1 & (PLAYER_STATE1_DEAD | PLAYER_STATE1_800000 | PLAYER_STATE1_8000000)) {
        return;
    }
    if ((play->transitionTrigger != TRANS_TRIGGER_OFF) || (play->transitionMode != TRANS_MODE_OFF)) {
        return;
    }
    if (play->roomCtx.curRoom.num < 0) {
        return;
    }

    sLastSpot.entrance = gSaveContext.save.entrance;
    sLastSpot.sceneId = play->sceneId;
    sLastSpot.room = play->roomCtx.curRoom.num;
    sLastSpot.pos = player->actor.world.pos;
    sLastSpot.yaw = player->actor.shape.rot.y;
    sLastSpot.playerParams = PLAYER_PARAMS(0xFF, PLAYER_START_MODE_B); // Same start mode as a pit respawn.
    sHaveSpot = true;
}

static bool can_manual_save(PlayState* play) {
    if (gSaveContext.gameMode != GAMEMODE_NORMAL) {
        return false;
    }
    if (play->pauseCtx.state != PAUSE_STATE_OFF) {
        return false;
    }
    if ((play->transitionTrigger != TRANS_TRIGGER_OFF) || (play->transitionMode != TRANS_MODE_OFF)) {
        return false;
    }
    if (play->gameOverCtx.state != GAMEOVER_INACTIVE) {
        return false;
    }
    if (gSaveContext.save.cutsceneIndex >= 0xFFF0) {
        return false;
    }
    if (play->sramCtx.saveBuf == NULL) {
        return false;
    }
    return true;
}

static void do_manual_save(PlayState* play) {
    if (!can_manual_save(play)) {
        Audio_PlaySfx(NA_SE_SY_ERROR);
        recomp_printf("[Save Anywhere] Can't save right now.\n");
        return;
    }

    // This also calls our recomp_on_autosave callback below, which adds Link's position.
    recomp_do_autosave(play);
    recomp_show_autosave_icon();
    recomp_reset_autosave_timer();
    Audio_PlaySfx(NA_SE_SY_DECIDE);
    recomp_printf("[Save Anywhere] Saved.\n");
}

// Runs at the start of every gameplay frame.
RECOMP_HOOK("Play_Update") void save_anywhere_on_play_update(PlayState* play) {
    Player* player = GET_PLAYER(play);
    if (player == NULL) {
        return;
    }

    track_spot(play, player);

    u16 combo = get_save_combo();
    Input* input = CONTROLLER1(&play->state);
    bool held = CHECK_BTN_ALL(input->cur.button, combo);

    if (held && !sComboWasHeld) {
        do_manual_save(play);
    }
    sComboWasHeld = held;
}

// Called by the game right before it writes an autosave (ours or its own timed one).
RECOMP_CALLBACK("*", recomp_on_autosave) void save_anywhere_on_autosave(PlayState* play) {
    u8* dest = play->sramCtx.saveBuf + SPOT_OFFSET;

    if (sHaveSpot && (sLastSpot.sceneId == play->sceneId)) {
        SavedSpot spot = sLastSpot;
        spot.magic = SPOT_MAGIC;
        spot.version = SPOT_VERSION;
        spot.time = gSaveContext.save.time;
        spot.day = gSaveContext.save.day;
        spot.check = spot_checksum(&spot);
        Lib_MemCpy(dest, &spot, sizeof(spot));
    } else {
        // No good spot yet: behave like a normal autosave.
        bzero(dest, sizeof(SavedSpot));
    }
}

// A real owl statue save doesn't have a spot. Clear any old one so it isn't used by mistake.
RECOMP_CALLBACK("*", recomp_on_owl_save) void save_anywhere_on_owl_save(void* owlStatue, PlayState* play) {
    if (play->sramCtx.saveBuf != NULL) {
        bzero(play->sramCtx.saveBuf + SPOT_OFFSET, sizeof(SavedSpot));
    }
}

// Called after a save file is loaded from the file select screen.
RECOMP_CALLBACK("*", recomp_after_load_save) void save_anywhere_after_load_save(FileSelectState* fileSelect, SramContext* sramCtx) {
    sPendingSpotValid = false;

    if ((gSaveContext.fileNum == 0xFF) || (sramCtx->saveBuf == NULL)) {
        return;
    }
    // Only owl/autosave slots can have a spot.
    if (!fileSelect->isOwlSave[gSaveContext.fileNum + 2]) {
        return;
    }

    SavedSpot spot;
    Lib_MemCpy(&spot, sramCtx->saveBuf + SPOT_OFFSET, sizeof(spot));

    if ((spot.magic != SPOT_MAGIC) || (spot.version != SPOT_VERSION) || (spot.check != spot_checksum(&spot))) {
        return;
    }
    // Make sure the spot belongs to this exact save (and isn't left over from an older one).
    if ((spot.time != gSaveContext.save.time) || (spot.day != gSaveContext.save.day)) {
        return;
    }

    sPendingSpot = spot;
    sPendingSpotValid = true;
    recomp_printf("[Save Anywhere] Loaded spot: entrance 0x%04X room %d\n", spot.entrance, spot.room);
}

// Runs when gameplay starts (after loading a file, or entering a new area).
RECOMP_HOOK("Play_Init") void save_anywhere_on_play_init(GameState* thisx) {
    sHaveSpot = false;
    sComboWasHeld = true; // Don't save on the very first frame if the buttons are already held.

    if (!sPendingSpotValid) {
        return;
    }
    sPendingSpotValid = false;

    RespawnData* respawn = &gSaveContext.respawn[RESPAWN_MODE_TOP];
    respawn->entrance = sPendingSpot.entrance;
    respawn->roomIndex = sPendingSpot.room;
    respawn->pos = sPendingSpot.pos;
    respawn->yaw = sPendingSpot.yaw;
    respawn->playerParams = sPendingSpot.playerParams;
    respawn->data = 0;
    respawn->tempSwitchFlags = 0;
    respawn->unk_18 = 0;
    respawn->tempCollectFlags = 0;

    // Falling into a pit right after loading should also bring Link back here.
    gSaveContext.respawn[RESPAWN_MODE_DOWN] = *respawn;

    gSaveContext.save.entrance = sPendingSpot.entrance;
    // Respawn flag 3 uses RESPAWN_MODE_TOP: loads the saved room and places Link at the saved position,
    // without the damage a pit respawn (flag 1) would cause.
    gSaveContext.respawnFlag = 3;
}
