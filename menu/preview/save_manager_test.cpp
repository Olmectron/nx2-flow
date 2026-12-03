// SPDX-License-Identifier: GPL-2.0-or-later

// Host unit tests for the save manager (Flow::MakeBackup / ListBackups / RestoreBackup / DeleteBackup, backup stamps and the
// sidecar each backup keeps). The card is a temporary folder (SetCardRoot), as in copy_test.cpp.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

#include "library.h"

namespace {

int g_checked = 0;
int g_failed = 0;

void Check(bool held, const std::string& what) {
    ++g_checked;
    if (!held) {
        ++g_failed;
        std::printf("FAILED: %s\n", what.c_str());
    }
}

bool WriteText(const std::string& card_path, const std::string& text) {
    Flow::MakeFolders(card_path.substr(0, card_path.rfind('/')));
    std::FILE* f = std::fopen(Flow::OnCard(card_path).c_str(), "wb");
    if (!f) {
        return false;
    }
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    return std::fclose(f) == 0 && ok;
}

std::string ReadText(const std::string& card_path, bool* exists = nullptr) {
    std::FILE* f = std::fopen(Flow::OnCard(card_path).c_str(), "rb");
    if (!f) {
        if (exists) {
            *exists = false;
        }
        return {};
    }
    if (exists) {
        *exists = true;
    }
    std::string out;
    char buf[4096];
    for (std::size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) {
        out.append(buf, n);
    }
    std::fclose(f);
    return out;
}

bool PathExists(const std::string& card_path) {
    struct stat st;
    return stat(Flow::OnCard(card_path).c_str(), &st) == 0;
}

// The restore area's folders, with their suffix (.old, .pending, ...): the tag before it is an internal detail.
std::vector<std::string> RestoreAreaDirs(const Flow::Game& game) {
    return Flow::ListFolders(Flow::BackupsFolder(game) + "/.restore");
}

// True when a folder in the game's restore area with the given suffix holds a file (by name) with this text.
bool AsideHolds(const Flow::Game& game, const std::string& suffix, const std::string& file, const std::string& text) {
    for (const std::string& dir : RestoreAreaDirs(game)) {
        if (dir.size() >= suffix.size() && dir.compare(dir.size() - suffix.size(), suffix.size(), suffix) == 0) {
            if (ReadText(Flow::BackupsFolder(game) + "/.restore/" + dir + "/" + file) == text) {
                return true;
            }
        }
    }
    return false;
}

Flow::Game MakeGame(const char* id = "0100aaaaaaaaa000") {
    Flow::Game game;
    game.id = id;
    game.title = "Test Game";
    return game;
}

void TestStampFormat() {
    // A fixed time: 2026-12-02 03:04:05 UTC.
    std::tm tm{};
    tm.tm_year = 2026 - 1900;
    tm.tm_mon = 12 - 1;
    tm.tm_mday = 2;
    tm.tm_hour = 3;
    tm.tm_min = 4;
    tm.tm_sec = 5;
    const std::time_t when = timegm(&tm);
    Check(Flow::BackupStamp(when) == "20261202-030405", "stamp is YYYYMMDD-HHMMSS in UTC");
}

void TestMakeListRestoreDelete() {
    const Flow::Game game = MakeGame("0100aaaaaaaab000");
    // the default slot's saved data
    Check(WriteText(Flow::SlotFolder(game, "") + "/save.dat", "SAVE_V1"), "seed default slot save.dat");
    Check(WriteText(Flow::SlotFolder(game, "") + "/meta.bin", "META_V1"), "seed default slot meta.bin");

    std::string name, error;
    Check(Flow::MakeBackup(game, "", Flow::SlotFolder(game, ""), name, error), "MakeBackup(default) succeeded: " + error);
    Check(!name.empty(), "backup got a name");
    Check(PathExists(Flow::BackupsFolder(game) + "/" + name), "backup folder exists");
    Check(PathExists(Flow::BackupsFolder(game) + "/" + name + ".meta"), "backup sidecar exists");
    Check(ReadText(Flow::BackupsFolder(game) + "/" + name + "/save.dat") == "SAVE_V1", "backup holds the save");
    Check(Flow::BackupSlot(game, name) == "default", "sidecar says the slot is default");
    Check(!Flow::BackupWhen(game, name).empty(), "sidecar records the time");

    const std::vector<std::string> listed = Flow::ListBackups(game);
    Check(listed.size() == 1 && listed[0] == name, "ListBackups shows the one backup");

    // the slot then changes; a restore brings the backup's files back
    Check(WriteText(Flow::SlotFolder(game, "") + "/save.dat", "SAVE_V2_changed"), "slot save.dat changed after backup");
    Check(Flow::RestoreBackup(game, name, Flow::SlotFolder(game, ""), error), "RestoreBackup succeeded: " + error);
    Check(ReadText(Flow::SlotFolder(game, "") + "/save.dat") == "SAVE_V1", "restore brought SAVE_V1 back");
    Check(ReadText(Flow::SlotFolder(game, "") + "/meta.bin") == "META_V1", "restore brought meta.bin back");
    Check(RestoreAreaDirs(game).size() == 1, "one set-aside copy in the restore area, no staging left");
    Check(AsideHolds(game, ".old", "save.dat", "SAVE_V2_changed"), "the slot's own saves are kept aside in the restore area");
    Check(Flow::SaveSlots(game).empty(), "the set-aside copy doesn't show up as a slot");

    Check(Flow::DeleteBackup(game, name), "DeleteBackup succeeded");
    Check(!PathExists(Flow::BackupsFolder(game) + "/" + name), "backup folder gone");
    Check(!PathExists(Flow::BackupsFolder(game) + "/" + name + ".meta"), "backup sidecar gone");
    Check(Flow::ListBackups(game).empty(), "ListBackups empty after delete");
}

void TestNamedSlot() {
    const Flow::Game game = MakeGame("0100aaaaaaaac000");
    const std::string slot = "Slot One";
    Check(WriteText(Flow::SlotFolder(game, slot) + "/data.bin", "NAMED_SLOT_DATA"), "seed named slot data.bin");

    std::string name, error;
    Check(Flow::MakeBackup(game, slot, Flow::SlotFolder(game, slot), name, error), "MakeBackup(named) succeeded: " + error);
    Check(Flow::BackupSlot(game, name) == slot, "sidecar keeps the named slot");
    Check(ReadText(Flow::BackupsFolder(game) + "/" + name + "/data.bin") == "NAMED_SLOT_DATA", "backup holds the named slot's file");

    // change the named slot, then restore into it
    Check(WriteText(Flow::SlotFolder(game, slot) + "/data.bin", "CHANGED"), "named slot changed");
    Check(Flow::RestoreBackup(game, name, Flow::SlotFolder(game, slot), error), "RestoreBackup(named) succeeded: " + error);
    Check(ReadText(Flow::SlotFolder(game, slot) + "/data.bin") == "NAMED_SLOT_DATA", "named slot restored");
    Check(AsideHolds(game, ".old", "data.bin", "CHANGED"), "the named slot's changed saves are kept aside in the restore area");
    // (the set-aside copy must not appear among the named slots: that is what would let it be chosen or deleted)
    Check(Flow::SaveSlots(game) == std::vector<std::string>{slot}, "the named slot is the only one listed after a restore");
}

void TestEmptySlot() {
    const Flow::Game game = MakeGame("0100aaaaaaaad000");
    std::string name, error;
    Check(!Flow::MakeBackup(game, "no-such-slot", Flow::SlotFolder(game, "no-such-slot"), name, error), "MakeBackup of an empty slot fails");
    Check(!error.empty(), "MakeBackup of an empty slot says why");

    // a slot folder that exists but holds nothing is refused too
    Flow::MakeFolders(Flow::SlotFolder(game, "default"));
    Check(!Flow::MakeBackup(game, "", Flow::SlotFolder(game, ""), name, error), "MakeBackup of an empty folder is refused");
}

void TestIncompleteBackupNotListed() {
    const Flow::Game game = MakeGame("0100aaaaaaaae000");
    // a backup copy cut off before its sidecar was written: a folder, no .meta
    Check(WriteText(Flow::BackupsFolder(game) + "/20260101-000000/save.dat", "PARTIAL"), "seed an incomplete backup folder");
    Check(Flow::ListBackups(game).empty(), "ListBackups leaves out a backup without its sidecar");
    Check(Flow::BackupSlot(game, "20260101-000000").empty(), "an incomplete backup has no slot");
    std::string error;
    Check(!Flow::RestoreBackup(game, "20260101-000000", Flow::SlotFolder(game, ""), error), "RestoreBackup refuses an incomplete backup");
}

void TestDeleteStrayAndIncomplete() {
    const Flow::Game game = MakeGame("0100aaaaaaaaf000");
    // a sidecar with no folder is a stray: deleting it drops the sidecar
    Check(WriteText(Flow::BackupsFolder(game) + "/20990101-000000.meta", "slot=default\nwhen=20990101-000000\n"), "seed a stray sidecar");
    Check(Flow::DeleteBackup(game, "20990101-000000"), "DeleteBackup of a stray sidecar succeeds");
    Check(!PathExists(Flow::BackupsFolder(game) + "/20990101-000000.meta"), "the stray sidecar is gone");

    // the state a failed delete leaves: the folder remains, its sidecar set apart as .incomplete
    Check(WriteText(Flow::BackupsFolder(game) + "/20990202-000000/save.dat", "LEFT"), "seed a half-deleted backup folder");
    Check(WriteText(Flow::BackupsFolder(game) + "/20990202-000000.meta.incomplete", "slot=default\n"), "seed its set-apart sidecar");
    Check(Flow::ListBackups(game).empty(), "a half-deleted backup is not listed");
    // a later delete finishes the job and clears the set-apart sidecar too
    Check(Flow::DeleteBackup(game, "20990202-000000"), "a later DeleteBackup finishes a failed one");
    Check(!PathExists(Flow::BackupsFolder(game) + "/20990202-000000.meta.incomplete"), "the set-apart sidecar is cleared");
}

void TestCollisionOrder() {
    const Flow::Game game = MakeGame("0100aaaaaaaah000");
    // backups made in the same second get -2, -3 … ; the list must stay newest-first past -9
    const std::string stamp = "20260101-000000";
    for (const std::string& name : {stamp, stamp + "-2", stamp + "-9", stamp + "-10", stamp + "-11"}) {
        Check(WriteText(Flow::BackupsFolder(game) + "/" + name + "/save.dat", "X"), "seed folder " + name);
        Check(WriteText(Flow::BackupsFolder(game) + "/" + name + ".meta", "slot=default\nwhen=" + stamp + "\n"), "seed note " + name);
    }
    const std::vector<std::string> listed = Flow::ListBackups(game);
    const std::vector<std::string> want{stamp + "-11", stamp + "-10", stamp + "-9", stamp + "-2", stamp};
    Check(listed == want, "ListBackups is newest-first past a tenth backup in the same second");
}

void TestSecondRestoreKeepsAside() {
    const Flow::Game game = MakeGame("0100aaaaaaaai000");
    const std::string slot = Flow::SlotFolder(game, "");
    Check(WriteText(slot + "/save.dat", "ORIGINAL"), "seed the slot's original saves");
    std::string name, error;
    Check(Flow::MakeBackup(game, "", slot, name, error), "MakeBackup for the second-restore test: " + error);
    // first restore: ORIGINAL is moved aside
    Check(Flow::RestoreBackup(game, name, slot, error), "first restore: " + error);
    Check(AsideHolds(game, ".old", "save.dat", "ORIGINAL"), "the first restore kept ORIGINAL aside");
    Check(RestoreAreaDirs(game).size() == 1, "one set-aside copy after the first restore");
    // change the slot, then a second restore: ORIGINAL is kept, SECOND goes under a free name, nothing overwritten
    Check(WriteText(slot + "/save.dat", "SECOND"), "change the slot before the second restore");
    Check(Flow::RestoreBackup(game, name, slot, error), "second restore: " + error);
    Check(AsideHolds(game, ".old", "save.dat", "ORIGINAL"), "the first aside copy is still there");
    Check(AsideHolds(game, ".old-2", "save.dat", "SECOND"), "the second restore kept SECOND aside under a free name");
}

void TestRestoreAreaNeverABackupOrSlot() {
    const Flow::Game game = MakeGame("0100aaaaaaaaj000");
    // a stray sidecar on the restore area's own name must not make it listable as a backup
    Check(WriteText(Flow::BackupsFolder(game) + "/.restore.meta", "slot=default\n"), "seed a stray sidecar on .restore");
    Check(Flow::ListBackups(game).empty(), ".restore is never listed as a backup, even with a stray sidecar");
    std::string error;
    Check(!Flow::RestoreBackup(game, ".restore", Flow::SlotFolder(game, ""), error), "RestoreBackup refuses .restore");
    Check(!Flow::DeleteBackup(game, ".restore"), "DeleteBackup refuses .restore");
}

void TestSlotTagsDiffer() {
    const Flow::Game game = MakeGame("0100aaaaaaaak000");
    // two slot folders that differ only by " " vs "_" must not share a set-aside name (tag is injective)
    const std::string a = Flow::SlotFolder(game, "slot 2");
    const std::string b = Flow::SlotFolder(game, "slot_2");
    Check(a != b, "the two slot folders differ");
    Check(WriteText(a + "/save.dat", "A"), "seed slot 'slot 2'");
    Check(WriteText(b + "/save.dat", "B"), "seed slot 'slot_2'");
    std::string name, error;
    Check(Flow::MakeBackup(game, "slot 2", a, name, error), "back up 'slot 2': " + error);
    Check(Flow::RestoreBackup(game, name, a, error), "restore 'slot 2': " + error);
    Check(Flow::RestoreBackup(game, name, b, error), "restore into 'slot_2': " + error);
    // each slot's set-aside copy lives under its own tag, so both keep independent asides
    int aside = 0;
    for (const std::string& dir : RestoreAreaDirs(game)) {
        if (dir.find(".old") != std::string::npos) {
            ++aside;
        }
    }
    Check(aside == 2, "the two slots kept separate set-aside copies");
}

void TestRecoverSlot() {
    const Flow::Game game = MakeGame("0100aaaaaaaag000");
    const std::string slot = Flow::SlotFolder(game, "");
    // Reach the state a cut-off restore leaves, through the engine's own naming: seed a slot, back it up, restore it
    // (which leaves the slot's saves as <tag>.old), then move the slot away and its aside to .pending, as a crash would.
    Check(WriteText(slot + "/save.dat", "PLAYER_SAVES"), "seed the slot's saves");
    std::string name, error;
    Check(Flow::MakeBackup(game, "", slot, name, error), "MakeBackup for the recovery test: " + error);
    Check(Flow::RestoreBackup(game, name, slot, error), "a restore to leave a set-aside copy: " + error);
    std::string old_dir;
    for (const std::string& dir : RestoreAreaDirs(game)) {
        if (dir.size() > 4 && dir.compare(dir.size() - 4, 4, ".old") == 0) {
            old_dir = dir;
        }
    }
    Check(!old_dir.empty(), "a .old set-aside copy exists to work from");
    const std::string area = Flow::BackupsFolder(game) + "/.restore/";
    const std::string tag = old_dir.substr(0, old_dir.size() - 4); // strip ".old"
    Check(Flow::RemoveFolder(slot), "remove the slot as a crash would");
    Check(std::rename(Flow::OnCard(area + old_dir).c_str(), Flow::OnCard(area + tag + ".pending").c_str()) == 0,
          "move the set-aside copy to .pending as a crash would");
    // now: slot gone, <tag>.pending holds its saves — RecoverSlot must put them back
    Check(Flow::RecoverSlot(game, slot), "RecoverSlot succeeded");
    Check(ReadText(slot + "/save.dat") == "PLAYER_SAVES", "RecoverSlot put the player's saves back");
    Check(!PathExists(area + tag + ".pending"), "the .pending copy is gone once recovered");
    // when the slot is there, RecoverSlot does nothing
    Check(Flow::RecoverSlot(game, slot), "RecoverSlot on an intact slot succeeds");
    Check(ReadText(slot + "/save.dat") == "PLAYER_SAVES", "RecoverSlot leaves an intact slot alone");
}

void TestNoteCannotNameAFolderOutside() {
    const Flow::Game game = MakeGame("0100aaaaaaaaal000");
    const std::string slot = Flow::SlotFolder(game, "");
    Check(WriteText(slot + "/save.dat", "LIVE"), "seed the slot's saves");
    std::string name, error;
    Check(Flow::MakeBackup(game, "", slot, name, error), "MakeBackup: " + error);
    // A note written by something else names a folder outside the game's own slots. The menu builds the folder to put the
    // backup back in from what the note says, so a restore must refuse such a path instead of moving that folder aside
    // and putting the backup in its place.
    const std::string said = "../../../../elsewhere";
    const std::string outside = Flow::SlotFolder(game, said);
    Check(WriteText(outside + "/keep.dat", "SOMETHING ELSE"), "seed a folder outside the game's slots");
    Check(WriteText(Flow::BackupsFolder(game) + "/" + name + ".meta", "slot=" + said + "\nwhen=" + name + "\n"),
          "a note that names a folder outside the game");
    Check(Flow::BackupSlot(game, name) == said, "the note's slot is read as it is written");
    Check(!Flow::RestoreBackup(game, name, outside, error), "RestoreBackup refuses a folder outside the game's slots");
    Check(!error.empty(), "and says why");
    Check(ReadText(outside + "/keep.dat") == "SOMETHING ELSE", "the folder outside the game is left as it was");
    Check(!PathExists(outside + "/save.dat"), "the backup wasn't put in its place");
    Check(RestoreAreaDirs(game).empty(), "nothing was moved into the restore area");
    // The same with ".." as the whole slot's name, at its end, and in its middle.
    Check(!Flow::RestoreBackup(game, name, Flow::SlotFolder(game, ".."), error), "RestoreBackup refuses a slot named ..");
    Check(!Flow::RestoreBackup(game, name, Flow::SlotFolder(game, "slot/.."), error), "RestoreBackup refuses a slot that ends in ..");
    Check(!Flow::RestoreBackup(game, name, Flow::SlotFolder(game, "a/../b"), error), "RestoreBackup refuses a slot with .. in it");
    Check(ReadText(outside + "/keep.dat") == "SOMETHING ELSE", "the folder outside the game is still as it was");
    // A slot's own folder is still restored.
    Check(WriteText(Flow::BackupsFolder(game) + "/" + name + ".meta", "slot=default\nwhen=" + name + "\n"), "the note names the default slot again");
    Check(Flow::RestoreBackup(game, name, slot, error), "RestoreBackup of the slot itself: " + error);
    Check(ReadText(slot + "/save.dat") == "LIVE", "the slot holds the backup");
}

void TestPutBackTheSavesFromBefore() {
    const Flow::Game game = MakeGame("0100aaaaaaaaam000");
    const std::string slot = Flow::SlotFolder(game, "");
    std::string name, error;
    Check(!Flow::RestoreAside(game, slot, error), "RestoreAside with nothing set aside fails");
    Check(!error.empty(), "and says why");
    Check(Flow::ListAsides(game, slot).empty(), "no copy of earlier saves is listed");

    Check(WriteText(slot + "/save.dat", "ORIGINAL"), "seed the slot's saves");
    Check(Flow::MakeBackup(game, "", slot, name, error), "MakeBackup: " + error);
    Check(WriteText(slot + "/save.dat", "CHANGED"), "the game saved over them since");
    Check(Flow::RestoreBackup(game, name, slot, error), "restore the backup: " + error);
    Check(ReadText(slot + "/save.dat") == "ORIGINAL", "the backup is in place");
    {
        const std::vector<std::string> asides = Flow::ListAsides(game, slot);
        Check(asides.size() == 1, "one copy of the saves from before is kept aside");
    }
    // It isn't the right one: the saves from before go back, and the backup's own are kept aside in their turn.
    Check(Flow::RestoreAside(game, slot, error), "RestoreAside puts the saves from before back: " + error);
    Check(ReadText(slot + "/save.dat") == "CHANGED", "the slot holds the saves from before the restore again");
    Check(AsideHolds(game, ".old", "save.dat", "CHANGED"), "the backup's saves are kept aside");
    {
        const std::vector<std::string> asides = Flow::ListAsides(game, slot);
        Check(asides.size() == 2, "both copies are kept: nothing is deleted");
        Check(asides.size() == 2 && asides[0].find(".old-2") != std::string::npos, "the newest copy is listed first");
    }
    // Again: the newest copy (the backup's) goes back.
    Check(Flow::RestoreAside(game, slot, error), "RestoreAside again: " + error);
    Check(ReadText(slot + "/save.dat") == "ORIGINAL", "the slot holds the newest copy");
    Check(AsideHolds(game, ".old", "save.dat", "CHANGED"), "the older copy is still kept");

    // A restore cut off between moving the slot aside and putting the backup in: the slot is gone, its saves wait as
    // .pending. Putting the saves from before back is then the recovery itself.
    Check(Flow::RestoreBackup(game, name, slot, error), "a restore to cut off: " + error);
    std::string old_dir;
    for (const std::string& dir : RestoreAreaDirs(game)) {
        if (dir.size() > 8 && dir.compare(dir.size() - 8, 8, ".pending") == 0) {
            old_dir = dir;
        }
    }
    const std::string area = Flow::BackupsFolder(game) + "/.restore/";
    std::string tag;
    for (const std::string& dir : RestoreAreaDirs(game)) {
        if (dir.size() > 4 && dir.compare(dir.size() - 4, 4, ".old") == 0) {
            tag = dir.substr(0, dir.size() - 4);
        }
    }
    Check(!tag.empty(), "a set-aside copy exists to work from");
    Check(Flow::RemoveFolder(slot), "remove the slot as a crash would");
    Check(std::rename(Flow::OnCard(area + tag + ".old").c_str(), Flow::OnCard(area + tag + ".pending").c_str()) == 0,
          "move it to .pending as a crash would");
    Check(Flow::RestoreAside(game, slot, error), "RestoreAside recovers the cut-off restore: " + error);
    Check(ReadText(slot + "/save.dat") == "CHANGED", "the slot's own saves are back");
    Check(!PathExists(area + tag + ".pending"), "the .pending copy is gone once recovered");
    (void)old_dir;
}

void TestRecoveryAfterDeletingLastBackup() {
    const Flow::Game game = MakeGame("0100aaaaaaaaan000");
    const std::string slot = Flow::SlotFolder(game, "");
    std::string name, error;
    Check(WriteText(slot + "/save.dat", "BACKUP"), "seed the backup data");
    Check(Flow::MakeBackup(game, "", slot, name, error), "back up the slot");
    Check(WriteText(slot + "/save.dat", "CURRENT"), "seed newer data in the slot");
    Check(Flow::RestoreBackup(game, name, slot, error), "restore the only backup");
    Check(Flow::DeleteBackup(game, name), "delete the only backup");
    Check(Flow::ListBackups(game).empty(), "no backups are left");
    Check(Flow::ListAsides(game, slot).size() == 1, "the previous save is still available");
    Check(Flow::RestoreAside(game, slot, error), "recover the previous save without a backup");
    Check(ReadText(slot + "/save.dat") == "CURRENT", "recovery restores the previous save bytes");
}

} // namespace

int main() {
    char tmpl[] = "/tmp/nx2_flow_save_test_XXXXXX";
    char* dir = mkdtemp(tmpl);
    if (!dir) {
        std::printf("FAILED: mkdtemp\n");
        return 1;
    }
    Flow::SetCardRoot(dir);

    TestStampFormat();
    TestMakeListRestoreDelete();
    TestNamedSlot();
    TestEmptySlot();
    TestIncompleteBackupNotListed();
    TestDeleteStrayAndIncomplete();
    TestCollisionOrder();
    TestSecondRestoreKeepsAside();
    TestRestoreAreaNeverABackupOrSlot();
    TestSlotTagsDiffer();
    TestRecoverSlot();
    TestNoteCannotNameAFolderOutside();
    TestPutBackTheSavesFromBefore();
    TestRecoveryAfterDeletingLastBackup();

    Flow::RemoveFolder("");
    rmdir(dir);

    std::printf("%d checks, %d failed\n", g_checked, g_failed);
    return g_failed == 0 ? 0 : 1;
}
