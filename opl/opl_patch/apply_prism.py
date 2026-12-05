"""OPL for Prism, OPL-G2 (2026-11-28): apply Prism's changes to a clean OPL tree (OPL @ b3a2199, AFL-3.0).
Licence of this script and of the changes it makes: Academic Free License 3.0, as OPL (../LICENSE_OPL_AFL-3.0.txt).

    python3 apply_prism.py <opl tree> <lr/opl dir>

- BDM devices start in Auto by default; OPL for Prism keeps its own settings files on the memory card
  (conf_prism_opl.cfg, conf_prism_last.cfg), so the user's own OPL settings neither break it nor get changed by it,
  and settings are never looked for, or written, on a BDM device that is the Prism card;
- on the Prism device the "USB prefix" setting is not used (Prism's folders are at the card's root);
- OPL-G4 (11-29): a Prism-card game's own settings (GSM, cheats and cheat picks, compatibility modes) are kept on the
  memory card, mc?:OPL/PRISMCFG/<startup>.cfg, never on the read-only card; the global game settings (GSM, cheat
  and PADEMU defaults) are OPL for Prism's own too (conf_prism_game.cfg). Cheat files are read from the card's CHT/;
  no VMC on the Prism device (MODE_FLAG_NO_VMC: the game menu says why, none is created, deleted or used at launch);
- a block device type BDM_TYPE_PRISM for the driver name "prs" (prism_bd), enabled like USB, so its games page
  shows (an unknown driver's page is hidden);
- prism_bd.irx built from lr/opl/prism_bd as modules/prism_bd and embedded; loaded with the other BDM drivers.
  It connects only on Prism's OPL carrier with a ready helper, so on any other disc it does nothing.
Each change must match exactly once, or nothing is written.
"""
import os
import shutil
import sys

tree, lrdir = sys.argv[1], sys.argv[2]

EDITS = {
    # 11-29: OPL's in-game reset (IGR) calls oplShutdown(0): it locks the device and unmounts it, and the EE resets
    # the IOP straight after, often inside the in-game prism_bd's 4 ms idle timer, so a stream could still be open in
    # the drive for the next IOP (the BIOS's modules, which have no ps_init). Stock DeviceStop() runs only for a
    # power-off; on the Prism device the unmount now stops it too (prism_bd ends its open stream). Other devices: no
    # change. (The name is compared by hand: GCC turns strncmp(.., "prs", 4) into strcmp, which cdvdman does not import.)
    "modules/iopcore/cdvdman/device-bdm.c": [
        ("void DeviceUnmount(void)\n{\n    DPRINTF(\"%s\\n\", __func__);\n}\n",
         "void DeviceUnmount(void)\n{\n    DPRINTF(\"%s\\n\", __func__);\n\n"
         "    // OPL for Prism: end the Prism device's open drive command before the IOP is reset (IGR)\n"
         "    if (g_bd != NULL && g_bd->name[0] == 'p' && g_bd->name[1] == 'r' && g_bd->name[2] == 's' && !g_bd->name[3])\n        g_bd->stop(g_bd);\n}\n"),
    ],
    "include/iosupport.h": [
        ("#define MODE_FLAG_NO_UPDATE  0x04 // Network update not supported.\n",
         "#define MODE_FLAG_NO_UPDATE  0x04 // Network update not supported.\n"
         "#define MODE_FLAG_NO_VMC     0x08 // OPL for Prism: no VMC on this device (the Prism card is read-only)\n"),
    ],
    "src/menusys.c": [
        # OPL-G4: the game menu's VMC entry, for a Prism game, says why instead (the menu is the same for every game)
        ("        } else if (menuID == GAME_VMC_SETTINGS) {\n"
         "            guiGameShowVMCMenu(selected_item->item->current->item.id, selected_item->item->userdata);\n",
         "        } else if (menuID == GAME_VMC_SETTINGS) {\n"
         "            if (((item_list_t *)selected_item->item->userdata)->flags & MODE_FLAG_NO_VMC) // OPL for Prism\n"
         "                guiMsgBox(\"Games on the Prism card save to the PS3's memory cards.\\nNo VMC file can be made on the card.\", 0, NULL);\n"
         "            else\n"
         "                guiGameShowVMCMenu(selected_item->item->current->item.id, selected_item->item->userdata);\n"),
        # 12-03 (Bananafuzzbuddy: "a good chunk of OPL wont 'work' on the PS3 like that NBD server ... cut that out"): the NBD server
        # exports the PS2's internal HDD over the network adapter; a PS3 has neither, so the item only says "running".
        # Hidden from the menu (handleLwnbdSrv and lwnbdsvr.irx stay in the ELF for now)
        ("    submenuAppendItem(&mainMenu, -1, NULL, MENU_START_NBD, _STR_STARTNBD);\n",
         "    // OPL for Prism: no NBD server item (it serves a PS2 HDD over the PS2 network adapter; a PS3 has neither)\n"),
    ],
    "include/bdmsupport.h": [
        ("#define BDM_TYPE_ATA     3\n",
         "#define BDM_TYPE_ATA     3\n#define BDM_TYPE_PRISM   4 // OPL for Prism: the SD card through the PS3 helper's window (prism_bd)\n"),
    ],
    "src/bdmsupport.c": [
        # G10f (11-30): a Prism-card game's GSM / Screen settings to the E01 helper, read as disc sectors at launch
        ("void bdmLaunchGame(item_list_t *itemList, int id, config_set_t *configSet)\n",
         "// OPL for Prism (G10f): the helper's settings sectors (lr/tree prism/lr.h LR_OPL_G / LR_OPL_GO)\n"
         "#define PRISM_SEC_G  1869824u\n#define PRISM_SEC_GO (PRISM_SEC_G + 65536u)\n\n"
         "static void prismSendScreen(config_set_t *configSet)\n{\n"
         "    static u8 buf[2048] __attribute__((aligned(64)));\n"
         "    sceCdRMode mode = {0, SCECdSpinNom, SCECdSecS2048, 0};\n"
         "    config_set_t *src = configSet;\n"
         "    int g = 0, on = 0, vm = 0, dx = 0, dy = 0, out = 0, fit = 0, sm = 0;\n"
         "    u32 code;\n\n"
         "    if (!configGetInt(configSet, CONFIG_ITEM_GSMSOURCE, &g))\n"
         "        src = configGetByType(CONFIG_GAME); // as InitGSMConfig: the game's own only when $GSMSource is there\n"
         "    if (configGetInt(src, CONFIG_ITEM_ENABLEGSM, &on) && on) {\n"
         "        configGetInt(src, CONFIG_ITEM_GSMVMODE, &vm);\n"
         "        configGetInt(src, CONFIG_ITEM_GSMXOFFSET, &dx);\n"
         "        configGetInt(src, CONFIG_ITEM_GSMYOFFSET, &dy);\n"
         "    }\n"
         "    configGetInt(src, \"$PrismOutput\", &out);\n"
         "    configGetInt(src, \"$PrismFit\", &fit);\n"
         "    configGetInt(src, \"$PrismSmooth\", &sm);\n"
         "    code = (u32)(vm & 31) | (on ? 32u : 0u) | ((u32)(out & 7) << 6) | ((u32)(fit & 3) << 9) | ((u32)(sm & 3) << 11);\n"
         "    if (sceCdRead(PRISM_SEC_G + code, 1, buf, &mode))\n        sceCdSync(0);\n"
         "    if (on && (dx || dy)) {\n"
         "        dx = dx < -128 ? -128 : dx > 127 ? 127 : dx;\n"
         "        dy = dy < -128 ? -128 : dy > 127 ? 127 : dy;\n"
         "        if (sceCdRead(PRISM_SEC_GO + (u32)((dx + 128) | ((dy + 128) << 8)), 1, buf, &mode))\n"
         "            sceCdSync(0);\n"
         "    }\n"
         "    printf(\"OPL for Prism: game settings %x to the helper (GSM %d mode %d, offsets %d %d)\\n\", code, on, vm, dx, dy);\n"
         "}\n\n"
         "void bdmLaunchGame(item_list_t *itemList, int id, config_set_t *configSet)\n"),
        ("    compatmask = sbPrepare(game, configSet, irx_size, irx, &index);\n",
         "    compatmask = sbPrepare(game, configSet, irx_size, irx, &index);\n"
         "    if (pDeviceData->bdmDeviceType == BDM_TYPE_PRISM) // OPL for Prism (G10f)\n"
         "        prismSendScreen(configSet);\n"),
        # 11-28: OPL looks for (and, with no memory card, creates) its settings file on the first BDM device that has
        # or takes one. Never the Prism card: it cannot be written, and a refused write spoils FatFs for the session.
        ("int bdmFindPartition(char *target, const char *name, int write)\n{\n    int i, fd;\n    char path[256];\n\n"
         "    for (i = 0; i < MAX_BDM_DEVICES; i++) {\n",
         "// OPL for Prism: is mass<i>: the Prism card (prism_bd, driver \"prs\")?\n"
         "static int bdmIsPrism(int i)\n{\n    char path[16], drv[8] = {0};\n    int dir;\n\n"
         "    sprintf(path, \"mass%d:/\", i);\n    dir = fileXioDopen(path);\n    if (dir < 0)\n        return 0;\n"
         "    fileXioIoctl2(dir, USBMASS_IOCTL_GET_DRIVERNAME, NULL, 0, drv, sizeof(drv) - 1);\n    fileXioDclose(dir);\n"
         "    return !strcmp(drv, \"prs\");\n}\n\n"
         "int bdmFindPartition(char *target, const char *name, int write)\n{\n    int i, fd;\n    char path[256];\n\n"
         "    for (i = 0; i < MAX_BDM_DEVICES; i++) {\n"
         "        if (bdmIsPrism(i))\n            continue; // OPL for Prism: never on the read-only Prism card\n"),
        # OPL-G4 (11-29, E01): MODE_FLAG_NO_VMC: Bananafuzzbuddy's "Create VMC" on a Prism game failed ("failed to format") and
        # the refused write broke the next start. A Prism game saves to the PS3's memory cards; no VMC on the card.
        ("        } else\n            pDeviceData->bdmDeviceType = BDM_TYPE_UNKNOWN;\n",
         "        } else if (!strcmp(pDeviceData->bdmDriver, \"prs\") && strlen(pDeviceData->bdmDriver) == 3) {\n"
         "            pDeviceData->bdmDeviceType = BDM_TYPE_PRISM;\n"
         "            itemList->flags = MODE_FLAG_NO_VMC; // OPL for Prism: read-only card, games save to the PS3's memory cards\n"
         "        } else\n"
         "            pDeviceData->bdmDeviceType = BDM_TYPE_UNKNOWN;\n"),
        # ... a VMC named in a Prism game's settings is not used at launch (mcemu would write to the card) ...
        ("        if (vmc_name[0]) {\n            have_error = 1;\n",
         "        if (vmc_name[0] && pDeviceData->bdmDeviceType != BDM_TYPE_PRISM) { // OPL for Prism: no VMC on the card\n"
         "            have_error = 1;\n"),
        # ... and is never created or deleted there (createSize 0 = only look)
        ("    return sysCheckVMC(pDeviceData->bdmPrefix, \"/\", name, createSize, NULL);\n",
         "    if (pDeviceData->bdmDeviceType == BDM_TYPE_PRISM && createSize != 0)\n"
         "        return -1; // OPL for Prism: never create or delete a VMC on the read-only card\n"
         "    return sysCheckVMC(pDeviceData->bdmPrefix, \"/\", name, createSize, NULL);\n"),
        # OPL-G2 console (11-28): OPL's "USB prefix" setting (usb_prefix, saved in mc0:OPL/conf_opl.cfg by any OPL;
        # Bananafuzzbuddy's says PS2USB) puts every BDM device's folders under that folder. Prism keeps a card's games at the
        # card's ROOT (PS2PRISM, PS2ISO), so on the Prism device the prefix would hide them all: the list came up empty
        # and OPL read nothing past the root directory (helper trace, DESIGN.md "G2 console try 3"). Not used there.
        ("        // If the device is backed by the ATA driver then get the supported LBA size for the drive.\n",
         "        // OPL for Prism: the Prism card's folders are at its root, whatever the USB prefix setting says\n"
         "        if (pDeviceData->bdmDeviceType == BDM_TYPE_PRISM)\n"
         "            snprintf(pDeviceData->bdmPrefix, sizeof(pDeviceData->bdmPrefix), \"mass%d:\", itemList->mode);\n\n"
         "        // If the device is backed by the ATA driver then get the supported LBA size for the drive.\n"),
        ("            case BDM_TYPE_ATA:\n                deviceEnabled = gEnableBdmHDD;\n                break;\n",
         "            case BDM_TYPE_ATA:\n                deviceEnabled = gEnableBdmHDD;\n                break;\n"
         "            case BDM_TYPE_PRISM:\n                deviceEnabled = (gBDMStartMode != START_MODE_DISABLED);\n                break;\n"),
        # The Prism card is read-only (no channel back to it). A failed folder creation leaves FatFs with a dirty
        # window it can never write back, and every later read on the volume fails (seen in the PCSX2 stand-in,
        # 11-28: the DVD folder was never read). Prism keeps OPL's files on the PS3's memory card instead.
        ("    sbCreateFolders(pDeviceData->bdmPrefix, 1);\n\n    return result;\n",
         "    if (pDeviceData->bdmDeviceType != BDM_TYPE_PRISM)\n        sbCreateFolders(pDeviceData->bdmPrefix, 1);\n\n    return result;\n"),
        ("    sbReadList(&pDeviceData->bdmGames, pDeviceData->bdmPrefix, &pDeviceData->bdmULSizePrev, &pDeviceData->bdmGameCount);\n",
         "    gSbReadOnly = (pDeviceData->bdmDeviceType == BDM_TYPE_PRISM);\n"
         "    sbReadList(&pDeviceData->bdmGames, pDeviceData->bdmPrefix, &pDeviceData->bdmULSizePrev, &pDeviceData->bdmGameCount);\n"
         "    gSbReadOnly = 0;\n"),
        ("    LOG(\"[USBMASS_BD]:\\n\");\n    sysLoadModuleBuffer(&usbmass_bd_irx, size_usbmass_bd_irx, 0, NULL);\n",
         "    LOG(\"[USBMASS_BD]:\\n\");\n    sysLoadModuleBuffer(&usbmass_bd_irx, size_usbmass_bd_irx, 0, NULL);\n\n"
         "    // OPL for Prism: the card in Prism's reader (connects only on Prism's OPL disc with the helper ready)\n"
         "    LOG(\"[PRISM_BD]:\\n\");\n    sysLoadModuleBuffer(&prism_bd_irx, size_prism_bd_irx, 0, NULL);\n"),
        # The Prism card cannot be written: delete and rename (behind OPL's "enable write operations") do nothing
        # there, as a refused write would leave FatFs a dirty window for the rest of the session
        ("    sbDelete(&pDeviceData->bdmGames, pDeviceData->bdmPrefix, \"/\", pDeviceData->bdmGameCount, id);\n",
         "    if (pDeviceData->bdmDeviceType == BDM_TYPE_PRISM)\n        return; // OPL for Prism: read-only\n"
         "    sbDelete(&pDeviceData->bdmGames, pDeviceData->bdmPrefix, \"/\", pDeviceData->bdmGameCount, id);\n"),
        ("    sbRename(&pDeviceData->bdmGames, pDeviceData->bdmPrefix, \"/\", pDeviceData->bdmGameCount, id, newName);\n",
         "    if (pDeviceData->bdmDeviceType == BDM_TYPE_PRISM)\n        return; // OPL for Prism: read-only\n"
         "    sbRename(&pDeviceData->bdmGames, pDeviceData->bdmPrefix, \"/\", pDeviceData->bdmGameCount, id, newName);\n"),
        # OPL-G4 (11-29): a Prism-card game's own settings live on the memory card (see src/supportbase.c below);
        # OPL's file layer makes the folder on the first save (checkFile, O_CREAT)
        ("    bdm_device_data_t *pDeviceData = (bdm_device_data_t *)itemList->priv;\n"
         "    return sbPopulateConfig(&pDeviceData->bdmGames[id], pDeviceData->bdmPrefix, \"/\");\n",
         "    bdm_device_data_t *pDeviceData = (bdm_device_data_t *)itemList->priv;\n"
         "    config_set_t *config;\n"
         "    char cfgDir[64];\n\n"
         "    // OPL for Prism: the Prism card cannot be written, so its games' own settings (GSM, cheats, compatibility)\n"
         "    // are kept on the memory card: mc?:OPL/PRISMCFG/<startup>.cfg\n"
         "    if (pDeviceData->bdmDeviceType == BDM_TYPE_PRISM) {\n"
         "        snprintf(cfgDir, sizeof(cfgDir), \"%s/PRISMCFG\", gBaseMCDir);\n"
         "        gSbCfgDir = cfgDir;\n"
         "    }\n"
         "    config = sbPopulateConfig(&pDeviceData->bdmGames[id], pDeviceData->bdmPrefix, \"/\");\n"
         "    gSbCfgDir = NULL;\n"
         "    return config;\n"),
        # OPL-G3: a game on the Prism device starts in BDM_PRS_MODE (the in-game prism_bd_ig.irx, no fake modules)
        ("    } else if (!strcmp(bdmCurrentDriver, \"ata\") && strlen(bdmCurrentDriver) == 3) {\n"
         "        settings->common.fakemodule_flags |= FAKE_MODULE_FLAG_DEV9;\n",
         "    } else if (!strcmp(bdmCurrentDriver, \"prs\") && strlen(bdmCurrentDriver) == 3) {\n"
         "        sysLaunchLoaderElf(filename, \"BDM_PRS_MODE\", irx_size, irx, size_mcemu_irx, bdm_mcemu_irx, EnablePS2Logo, compatmask);\n"
         "    } else if (!strcmp(bdmCurrentDriver, \"ata\") && strlen(bdmCurrentDriver) == 3) {\n"
         "        settings->common.fakemodule_flags |= FAKE_MODULE_FLAG_DEV9;\n"),
        # SPLIT IMAGES (12-01, see supportbase.c): a file's fragment list covers whole clusters (ps2sdk bdmfs_fatfs
        # get_frag_list), so a part whose size is not a whole number of clusters ends in unused bytes, and the next
        # part's data would be read that many bytes late. 0xFFFF0000 is not a multiple of exFAT's 128 KiB clusters
        # (cards of 32 GB and more). Each part is cut to its own size in 512-byte sectors; a part before the last must
        # be a whole number of them. Layer 1 of a two-layer game is looked for in the part that holds its sector.
        ("    u8 iTotalFragCount = 0;\n",
         "    u8 iTotalFragCount = 0;\n"
         "    u64 prismPartBytes[16]; // OPL for Prism: each part's size, for a split set's layer 1\n"),
        ("        iso_frag->frag_count += iFragCount;\n        iTotalFragCount += iFragCount;\n\n"
         "        isoTotalBytes += lseek64(fd, 0, SEEK_END);\n",
         "        u64 partBytes = lseek64(fd, 0, SEEK_END);\n"
         "        if (game->parts > 1) { // OPL for Prism: a split set: this part's fragments end where its bytes do\n"
         "            u64 want = (partBytes + 511) / 512, have = 0;\n"
         "            int k, used = 0;\n\n"
         "            if ((partBytes & 511) && i < game->parts - 1) {\n"
         "                close(fd);\n"
         "                sbUnprepare(&settings->common);\n"
         "                guiMsgBox(_l(_STR_ERR_FILE_INVALID), 0, NULL);\n"
         "                return;\n"
         "            }\n"
         "            for (k = 0; k < iFragCount && have < want; k++) {\n"
         "                bd_fragment_t *f = &settings->frags[iTotalFragCount + k];\n\n"
         "                if (have + f->count > want)\n                    f->count = (u32)(want - have);\n"
         "                have += f->count;\n"
         "                used = k + 1;\n"
         "            }\n"
         "            for (k = used; k < iFragCount; k++)\n"
         "                memset(&settings->frags[iTotalFragCount + k], 0, sizeof(bd_fragment_t));\n"
         "            printf(\"OPL for Prism: part %d, %u fragments of %d used, %u of %u sectors\\n\", i, used, iFragCount, (u32)have, (u32)want);\n"
         "            iFragCount = used;\n"
         "            if (i < 16)\n                prismPartBytes[i] = partBytes;\n"
         "        }\n"
         "        iso_frag->frag_count += iFragCount;\n        iTotalFragCount += iFragCount;\n\n"
         "        isoTotalBytes += partBytes;\n"),
        ("        default: // Raw ISO9660 disc image; one part.\n"
         "            layer1_part = 0;\n            layer1_offset = layer1_start;\n",
         "        default: // Raw ISO9660 disc image; one part.\n"
         "            layer1_part = 0;\n            layer1_offset = layer1_start;\n"
         "            if (game->parts > 1) { // OPL for Prism: a split set: the part that holds layer 1's first sector\n"
         "                u64 at = (u64)layer1_start * 2048;\n\n"
         "                while (layer1_part < game->parts - 1 && layer1_part < 15 && at >= prismPartBytes[layer1_part]) {\n"
         "                    at -= prismPartBytes[layer1_part];\n"
         "                    layer1_part++;\n"
         "                }\n"
         "                layer1_offset = (u32)(at / 2048);\n"
         "                sbCreatePath(game, partname, pDeviceData->bdmPrefix, \"/\", layer1_part);\n"
         "            }\n"),
    ],
    "src/opl.c": [
        ("    gBDMStartMode = START_MODE_DISABLED;\n    gHDDStartMode = START_MODE_DISABLED;\n",
         "    gBDMStartMode = START_MODE_AUTO; // OPL for Prism: the card's games show without a trip to the settings\n"
         "    gHDDStartMode = START_MODE_DISABLED;\n"),
        # 11-28: settings are looked for on the PS3's memory card only. Stock OPL, finding none there, searches every
        # BDM device for conf_opl.cfg (it could pick the read-only Prism card and later write to it) and waits up to
        # 5 s for a PS2 hard disk; a PS3 always has its memory card.
        ("static int tryAlternateDevice(int types)\n{\n    char pwd[8];\n    int value;\n    DIR *dir;\n\n    getcwd(pwd, sizeof(pwd));\n",
         "static int tryAlternateDevice(int types)\n{\n    char pwd[8];\n    int value;\n    DIR *dir;\n\n"
         "    // OPL for Prism: no settings on the memory card yet: start from the defaults and keep them there\n"
         "    if (sysCheckMC() >= 0) {\n        configPrepareNotifications(gBaseMCDir);\n        showCfgPopup = 0;\n        return 0;\n    }\n\n"
         "    getcwd(pwd, sizeof(pwd));\n"),
        # Prism menu (11-29): OPL's miniInit (its no-GUI start) forces the iLink, MX4SIO and BDM-HDD drivers on ("iLink
        # will break pcsx2 however": the headless start hung there in the PC stand-in). A PS3 has none of them; OPL for
        # Prism needs only the Prism card's driver, which bdmLoadModules loads anyway.
        ("        gEnableILK = 1; // iLink will break pcsx2 however.\n        gEnableMX4SIO = 1;\n        gEnableBdmHDD = 1;\n",
         "        gEnableILK = 0; // OPL for Prism: no iLink, MX4SIO or PS2 hard disk on a PS3 (iLink hangs PCSX2)\n"
         "        gEnableMX4SIO = 0;\n        gEnableBdmHDD = 0;\n"),
        # Prism menu, first console run (11-29 ~16:25, E01): Street Fighter froze the console at the headless start, right
        # after the card's partitions mounted. Bananafuzzbuddy's memory card had no conf_prism_opl.cfg (OPL for Prism had never
        # saved its own settings), so miniInit went on to checkLoadConfigBDM, which loads the PS2 HARD DISK drivers
        # (dev9 + atad) and waits for a disk. A PS3 has no such hardware. The PC stand-in, given the same card, showed
        # that path ("dev9: CXD9611 detected", "atad: Unable to detect HDD 0"); PCSX2 emulates DEV9, so it went on there.
        # As OPL's own menu start (tryAlternateDevice, above): with a memory card, settings are looked for there only.
        ("        if (!(ret & CONFIG_OPL)) {\n            if (mode == BDM_MODE)\n                ret = checkLoadConfigBDM(CONFIG_ALL);\n",
         "        if (!(ret & CONFIG_OPL) && sysCheckMC() < 0) { // OPL for Prism: no BDM / PS2 hard disk search on a PS3\n"
         "            if (mode == BDM_MODE)\n                ret = checkLoadConfigBDM(CONFIG_ALL);\n"),
        # OPL-G7 + the Prism menu (11-29, Bananafuzzbuddy): a HEADLESS start: "start this game from the Prism card with its saved
        # settings", with no OPL screen at all. Asked for in either of two ways:
        #   - by the Prism menu (lr/launcher), which runs this ELF with the arguments  prism-launch <name> <id>
        #   - by Prism's PS3 app, in the carrier's marker (sector 15; the helper and prism_bd ignore these lines):
        #       launch=<name>\nstartup=<id>\n
        # <name> is the game's file name without .iso. OPL's own miniInit (no GUI) brings up the card and the settings;
        # the game is looked for in PS2PRISM / PS2ISO / DVD / CD on the Prism device and started by bdmLaunchGame, as
        # OPL's own auto-launch does, with its settings from mc?:OPL/PRISMCFG/<id>.cfg. Not on the card: this ELF starts
        # again with the argument "prism-menu", which ignores the marker, so OPL's menu comes up (never a loop).
        ("// --------------------- Main --------------------\n",
         "// OPL for Prism: the game named in the disc's marker (launch= and startup=); 0 if none\n"
         "static int prismReadMarker(char *name, int nlen, char *startup, int slen)\n{\n"
         "    static u8 buf[2048] __attribute__((aligned(64)));\n"
         "    sceCdRMode mode = {0, SCECdSpinNom, SCECdSecS2048, 0};\n"
         "    char *p, *e;\n\n"
         "    name[0] = startup[0] = '\\0';\n"
         "    if (!sceCdRead(15, 1, buf, &mode))\n        return 0;\n"
         "    sceCdSync(0);\n"
         "    if (memcmp(buf, \"PRISMLR1\\n\", 9) != 0)\n        return 0;\n"
         "    buf[511] = '\\0'; // the marker is 512 bytes\n"
         "    if (!strstr((char *)buf, \"mode=opl\"))\n        return 0;\n"
         "    for (p = (char *)buf; *p; p = e) {\n"
         "        for (e = p; *e && *e != '\\n'; e++)\n            ;\n"
         "        if (*e)\n            *e++ = '\\0';\n"
         "        if (!strncmp(p, \"launch=\", 7))\n"
         "            snprintf(name, nlen, \"%s\", p + 7);\n"
         "        else if (!strncmp(p, \"startup=\", 8))\n"
         "            snprintf(startup, slen, \"%s\", p + 8);\n"
         "    }\n"
         "    return name[0] && startup[0];\n"
         "}\n\n"
         "#include <sys/stat.h>\n\n"
         "// OPL for Prism: start <name> (<id>) from the Prism card with its saved settings and no OPL screen. Returns only\n"
         "// when the game is not on the card and this ELF could not start again into its menu.\n"
         "// OPL for Prism: wait ms milliseconds on the EE's Count register (294.912 MHz)\n"
         "static void prismWaitMs(int ms)\n{\n"
         "    u32 t0, t;\n\n"
         "    __asm__ __volatile__(\"mfc0 %0, $9\" : \"=r\"(t0));\n"
         "    do\n        __asm__ __volatile__(\"mfc0 %0, $9\" : \"=r\"(t));\n"
         "    while ((u32)(t - t0) < (u32)ms * 294912u);\n"
         "}\n\n"
         "static void prismLaunchHeadless(const char *name, const char *startup, char *self)\n{\n"
         "    static const char *dirs[4] = {\"PS2PRISM\", \"PS2ISO\", \"DVD\", \"CD\"};\n"
         "    static const char *exts[4] = {\".iso\", \".bin\", \".iso.0\", \".bin.0\"};\n"
         "    char path[256], drv[8];\n"
         "    struct stat st;\n"
         "    int i, d = 0, dir, idx = 0, found = -1, tries, seen = 0;\n"
         "    config_set_t *configSet;\n\n"
         "    printf(\"OPL for Prism: headless start of %s (%s)\\n\", name, startup);\n"
         "    miniInit(BDM_MODE);\n"
         "    // the card's partitions mount at prism_bd's start, one after another: poll every 50 ms until the game is\n"
         "    // found, up to 5 s (11-29 console trace: OPL's fixed delay(8) here was 2.4 s of every start)\n"
         "    for (tries = 0; tries < 100 && found < 0; tries++) {\n"
         "        for (i = 0; i <= 4 && found < 0; i++) {\n"
         "            snprintf(path, sizeof(path), \"mass%d:/\", i);\n"
         "            dir = fileXioDopen(path);\n"
         "            if (dir < 0)\n                continue;\n"
         "            memset(drv, 0, sizeof(drv));\n"
         "            fileXioIoctl2(dir, USBMASS_IOCTL_GET_DRIVERNAME, NULL, 0, drv, sizeof(drv) - 1);\n"
         "            fileXioIoctl2(dir, USBMASS_IOCTL_GET_DEVICE_NUMBER, NULL, 0, &idx, sizeof(idx));\n"
         "            fileXioDclose(dir);\n"
         "            if (strcmp(drv, \"prs\") != 0)\n                continue;\n"
         "            seen = 1;\n"
         "            // G12 (11-30): <name>.iso in the four folders, then <name>.bin (a raw CD); split images (12-01): then\n"
         "            // part 0 of a split set, <name>.iso.0 / <name>.bin.0\n"
         "            for (d = 0; d < 16; d++) {\n"
         "                snprintf(path, sizeof(path), \"mass%d:%s/%s%s\", i, dirs[d % 4], name, exts[d / 4]);\n"
         "                if (stat(path, &st) == 0) {\n                    found = i;\n                    break;\n                }\n"
         "            }\n"
         "        }\n"
         "        if (found >= 0)\n            break;\n"
         "        prismWaitMs(50);\n"
         "    }\n"
         "    if (found < 0) {\n"
         "        printf(\"OPL for Prism: %s is not on the Prism card: OPL's menu instead\\n\", name);\n"
         "        if (self) {\n"
         "            char *args[1] = {\"prism-menu\"};\n"
         "            LoadExecPS2(self, 1, args);\n"
         "        }\n"
         "        return;\n"
         "    }\n"
         "    gAutoLaunchBDMGame = malloc(sizeof(base_game_info_t));\n"
         "    memset(gAutoLaunchBDMGame, 0, sizeof(base_game_info_t));\n"
         "    snprintf(gAutoLaunchBDMGame->name, sizeof(gAutoLaunchBDMGame->name), \"%s\", name);\n"
         "    snprintf(gAutoLaunchBDMGame->extension, sizeof(gAutoLaunchBDMGame->extension), (d / 4) & 1 ? \".bin\" : \".iso\");\n"
         "    snprintf(gAutoLaunchBDMGame->startup, sizeof(gAutoLaunchBDMGame->startup), \"%s\", startup);\n"
         "    gAutoLaunchBDMGame->media = (d % 4 == 3 || ((d / 4) & 1)) ? SCECdPS2CD : SCECdPS2DVD; // a .bin is a CD\n"
         "    gAutoLaunchBDMGame->format = GAME_FORMAT_ISO;\n"
         "    gAutoLaunchBDMGame->parts = 1;\n"
         "    gAutoLaunchBDMGame->sizeMB = st.st_size >> 20;\n"
         "    if (d >= 8) { // split images: count the parts that follow part 0 (at most 16)\n"
         "        while (gAutoLaunchBDMGame->parts < 16) {\n"
         "            snprintf(path, sizeof(path), \"mass%d:%s/%s%s.%d\", found, dirs[d % 4], name, exts[(d / 4) - 2], gAutoLaunchBDMGame->parts);\n"
         "            if (stat(path, &st) != 0)\n                break;\n"
         "            gAutoLaunchBDMGame->sizeMB += st.st_size >> 20;\n"
         "            gAutoLaunchBDMGame->parts++;\n"
         "        }\n"
         "    }\n"
         "    gAutoLaunchDeviceData = malloc(sizeof(bdm_device_data_t));\n"
         "    memset(gAutoLaunchDeviceData, 0, sizeof(bdm_device_data_t));\n"
         "    snprintf(gAutoLaunchDeviceData->bdmDriver, sizeof(gAutoLaunchDeviceData->bdmDriver), \"prs\");\n"
         "    gAutoLaunchDeviceData->massDeviceIndex = idx;\n"
         "    gAutoLaunchDeviceData->bdmDeviceType = BDM_TYPE_PRISM;\n"
         "    snprintf(gAutoLaunchDeviceData->bdmPrefix, sizeof(gAutoLaunchDeviceData->bdmPrefix), \"mass%d:\", found);\n"
         "    snprintf(path, sizeof(path), \"%s/PRISMCFG/%s.cfg\", gBaseMCDir, startup);\n"
         "    configSet = configAlloc(0, NULL, path);\n"
         "    configRead(configSet);\n"
         "    printf(\"OPL for Prism: %s%s is in mass%d:%s; its settings: %s\\n\", name, gAutoLaunchBDMGame->extension, found, dirs[d % 4], path);\n"
         "    bdmLaunchGame(NULL, -1, configSet);\n"
         "}\n\n"
         "// --------------------- Main --------------------\n"),
        ("    ResetDeckardXParams();\n",
         "    ResetDeckardXParams();\n\n"
         "    // OPL for Prism: a headless start, asked for by the Prism menu (arguments) or by Prism's PS3 app (the marker)\n"
         "    {\n"
         "        char pname[64], pid[16];\n\n"
         "        if (argc == 4 && !strcmp(argv[1], \"prism-launch\"))\n"
         "            prismLaunchHeadless(argv[2], argv[3], argv[0]);\n"
         "        else if (!(argc >= 2 && !strcmp(argv[1], \"prism-menu\")) && prismReadMarker(pname, sizeof(pname), pid, sizeof(pid)))\n"
         "            prismLaunchHeadless(pname, pid, argc > 0 ? argv[0] : NULL);\n"
         "    }\n"),
    ],
    # 11-28 (G2 on the E01): OPL for Prism keeps its OWN settings. It shares the memory card with any OPL the user
    # runs on its own, and that OPL's saved settings broke it: a "USB prefix" hid the card's folders, "devices start
    # by hand" made the card's page wait for a key, and "BDM off" would hide it altogether. With its own files the
    # fork starts from its defaults (BDM on, auto) and never changes the user's own OPL settings either.
    "src/config.c": [
        ("    \"conf_opl.cfg\",\n    \"conf_last.cfg\",\n",
         "    \"conf_prism_opl.cfg\", // OPL for Prism: its own settings, apart from the user's own OPL\n    \"conf_prism_last.cfg\",\n"),
        # OPL-G4 (11-29): the global game settings (GSM, cheats, PADEMU defaults) too, so turning GSM or cheats on for
        # every game in OPL for Prism does not turn them on in the user's own OPL
        ("    \"conf_game.cfg\",\n",
         "    \"conf_prism_game.cfg\", // OPL for Prism: its own global game settings (GSM, cheats, PADEMU)\n"),
    ],
    # The game list cache (DVD/games.bin, CD/games.bin) is written on every scan. On the read-only Prism card that
    # write fails and leaves FatFs a dirty window it cannot flush: the ISO could then not even be opened ("Error,
    # could not run the item", PCSX2 stand-in 11-28, trace: WRITE 4067 = the DVD folder). Scans of the Prism device
    # set gSbReadOnly; the cache is simply not kept there.
    "include/supportbase.h": [
        ("int sbReadList(base_game_info_t **list, const char *prefix, int *fsize, int *gamecount);\n",
         "int sbReadList(base_game_info_t **list, const char *prefix, int *fsize, int *gamecount);\n"
         "extern int gSbReadOnly; // OPL for Prism: the device being scanned cannot be written\n"),
        ("config_set_t *sbPopulateConfig(base_game_info_t *game, const char *prefix, const char *sep);\n",
         "config_set_t *sbPopulateConfig(base_game_info_t *game, const char *prefix, const char *sep);\n"
         "extern const char *gSbCfgDir; // OPL for Prism: where the next sbPopulateConfig keeps the game's settings\n"),
    ],
    "src/supportbase.c": [
        # Prism menu (11-29): in a headless start (no GUI) the cheat-pick screen cannot be drawn; the picks saved
        # in the game's settings ($CheatSel...) apply as they are
        ("                guiManageCheats(configSet);\n",
         "                if (gAutoLaunchBDMGame == NULL) // OPL for Prism: no screen in a headless start\n"
         "                    guiManageCheats(configSet);\n"),
        # OPL-G4 (11-29): a game's own settings file is <device>CFG/<startup>.cfg. For the Prism card (read-only: a
        # refused write spoils FatFs for the session) bdmGetConfig sets gSbCfgDir to a folder on the memory card, so
        # the per-game GSM / cheat / compatibility settings are read and saved there. NULL = stock.
        ("config_set_t *sbPopulateConfig(base_game_info_t *game, const char *prefix, const char *sep)\n{\n",
         "const char *gSbCfgDir = NULL;\n\n"
         "config_set_t *sbPopulateConfig(base_game_info_t *game, const char *prefix, const char *sep)\n{\n"),
        ("    snprintf(path, sizeof(path), \"%sCFG%s%s.cfg\", prefix, sep, game->startup);\n",
         "    if (gSbCfgDir) // OPL for Prism: this device's games keep their settings on the memory card\n"
         "        snprintf(path, sizeof(path), \"%s/%s.cfg\", gSbCfgDir, game->startup);\n"
         "    else\n"
         "        snprintf(path, sizeof(path), \"%sCFG%s%s.cfg\", prefix, sep, game->startup);\n"),
        ("static int updateISOGameList(const char *path, const struct game_cache_list *cache, const struct game_list_t *head, int count)\n{\n",
         "int gSbReadOnly = 0;\n\n"
         "static int updateISOGameList(const char *path, const struct game_cache_list *cache, const struct game_list_t *head, int count)\n{\n"
         "    if (gSbReadOnly) // OPL for Prism: no game list cache on a read-only device\n        return 0;\n"),
        # G2 on the E01 (11-28): Prism keeps a card's PS2 games in /PS2PRISM and /PS2ISO (lr/app/src/games.c), and
        # Bananafuzzbuddy's card has no CD or DVD folder. On the Prism device both are scanned; each .iso is a DVD, as Prism
        # and webMAN start one. (Split images, name.iso.0 / .1, are not listed yet.)
        ("    snprintf(path, sizeof(path), \"%sDVD\", prefix);\n"
         "    if ((result = scanForISO(path, SCECdPS2DVD, &dlist_head)) >= 0) {\n"
         "        count = count < 0 ? result : count + result;\n    }\n",
         "    snprintf(path, sizeof(path), \"%sDVD\", prefix);\n"
         "    if ((result = scanForISO(path, SCECdPS2DVD, &dlist_head)) >= 0) {\n"
         "        count = count < 0 ? result : count + result;\n    }\n\n"
         "    // OPL for Prism: Prism's own game folders on the Prism card\n"
         "    if (gSbReadOnly) {\n"
         "        struct game_list_t *g;\n\n"
         "        snprintf(path, sizeof(path), \"%sPS2PRISM\", prefix);\n"
         "        if ((result = scanForISO(path, SCECdPS2DVD, &dlist_head)) >= 0)\n"
         "            count = count < 0 ? result : count + result;\n"
         "        snprintf(path, sizeof(path), \"%sPS2ISO\", prefix);\n"
         "        if ((result = scanForISO(path, SCECdPS2DVD, &dlist_head)) >= 0)\n"
         "            count = count < 0 ? result : count + result;\n"
         "        // what was listed, for the PCSX2 stand-in's log (nothing reads EE printf on the console)\n"
         "        for (g = dlist_head; g; g = g->next)\n"
         "            printf(\"OPL for Prism: listed %s%s, startup %s\\n\", g->gameinfo.name, g->gameinfo.extension, g->gameinfo.startup);\n"
         "    }\n"),
        # ... and a game's folder is found again by looking: OPL's own CD / DVD first (so every other device behaves
        # exactly as stock OPL), then PS2PRISM, then PS2ISO. Launch, config and delete/rename build paths this way.
        ("static void sbCreatePath_name(const base_game_info_t *game, char *path, const char *prefix, const char *sep, int part, const char *game_name)\n",
         "// OPL for Prism: the folder holding a game's image (see sbReadList)\n"
         "static const char *sbGameDir(const base_game_info_t *game, const char *prefix, const char *sep, const char *game_name)\n"
         "{\n"
         "    const char *dirs[3] = {(game->media == SCECdPS2CD) ? \"CD\" : \"DVD\", \"PS2PRISM\", \"PS2ISO\"};\n"
         "    char p[256];\n"
         "    struct stat st;\n"
         "    int i;\n\n"
         "    for (i = 0; i < 3; i++) {\n"
         "        if (game->format == GAME_FORMAT_OLD_ISO)\n"
         "            snprintf(p, sizeof(p), \"%s%s%s%s.%s%s\", prefix, dirs[i], sep, game->startup, game_name, game->extension);\n"
         "        else\n"
         "            snprintf(p, sizeof(p), \"%s%s%s%s%s\", prefix, dirs[i], sep, game_name, game->extension);\n"
         "        if (game->parts > 1) // OPL for Prism (split images): a split set is found by its part 0\n"
         "            strncat(p, \".0\", sizeof(p) - strlen(p) - 1);\n"
         "        if (stat(p, &st) == 0)\n"
         "            return dirs[i];\n"
         "    }\n"
         "    return dirs[0];\n"
         "}\n\n"
         "static void sbCreatePath_name(const base_game_info_t *game, char *path, const char *prefix, const char *sep, int part, const char *game_name)\n"),
        ("prefix, (game->media == SCECdPS2CD) ? \"CD\" : \"DVD\", sep, game_name, game->extension);",
         "prefix, sbGameDir(game, prefix, sep, game_name), sep, game_name, game->extension);"),
        ("prefix, (game->media == SCECdPS2CD) ? \"CD\" : \"DVD\", sep, game->startup, game_name,",
         "prefix, sbGameDir(game, prefix, sep, game_name), sep, game->startup, game_name,"),
        ("prefix, sep, game->media == SCECdPS2CD ? \"CD\" : \"DVD\", sep, game->name, game->extension);",
         "prefix, sep, sbGameDir(game, prefix, sep, game->name), sep, game->name, game->extension);"),
        ("prefix, sep, game->media == SCECdPS2CD ? \"CD\" : \"DVD\", sep, game->startup, game->name,",
         "prefix, sep, sbGameDir(game, prefix, sep, game->name), sep, game->startup, game->name,"),
        # G12 (11-30, Bananafuzzbuddy: "let's also make it recognize .bin"): a raw CD image (2352-byte sectors, the CD sync at
        # byte 0) is listed as a CD game. Its SYSTEM.CNF is read through isofs, which reads such an image (below);
        # in game, cdvdman does (below). The media size is counted in 2352-byte sectors.
        ("    if (strcasecmp(&name[size - 4], \".iso\") == 0 || strcasecmp(&name[size - 4], \".zso\") == 0) {\n",
         "    if (strcasecmp(&name[size - 4], \".iso\") == 0 || strcasecmp(&name[size - 4], \".zso\") == 0 ||\n"
         "        strcasecmp(&name[size - 4], \".bin\") == 0) { // OPL for Prism (G12): a raw CD image too\n"),
        ("            game->parts = 1;\n            game->media = type;\n",
         "            game->parts = 1;\n            game->media = type;\n"
         "            if (!strcasecmp(game->extension, \".bin\"))\n"
         "                game->media = SCECdPS2CD; // OPL for Prism (G12): a raw .bin is a CD, whatever its folder\n"),
        ("u32 sbGetISO9660MaxLBA(const char *path)\n",
         "// OPL for Prism (G12): the first 16 bytes of a raw CD image: sync (00 FF x10 00), MSF 00:02:00, mode 1 or 2\n"
         "int sbIsRawCd(const u8 *s)\n{\n"
         "    int i;\n\n"
         "    if (s[0] || s[11] || s[12] || s[13] != 2 || s[14] || (s[15] != 1 && s[15] != 2))\n        return 0;\n"
         "    for (i = 1; i < 11; i++)\n        if (s[i] != 0xff)\n            return 0;\n"
         "    return 1;\n}\n\n"
         "u32 sbGetISO9660MaxLBA(const char *path)\n"),
        # G12 (11-30, Crazy Taxi on the E01 + the PCSX2 stand-in; Guitar Hero 1 on the A01 tester's CECHA): OPL's IGR hook
        # on the game's pad open breaks early games' own PADMAN ("padman: DMA Busy" forever, the game waits at its title
        # screen). On a PS3 the PS button's menu quits or restarts a game, so a Prism-card game (its settings live in
        # PRISMCFG) gets Mode 6 (IGR off) unless its settings say otherwise ($Compatibility present, 0 included).
        ("    int compatmask = 0;\n    configGetInt(configSet, CONFIG_ITEM_COMPAT, &compatmask);\n",
         "    int compatmask = 0;\n"
         "    if (!configGetInt(configSet, CONFIG_ITEM_COMPAT, &compatmask) && configSet->filename &&\n"
         "        strstr(configSet->filename, \"/PRISMCFG/\"))\n"
         "        compatmask = COMPAT_MODE_6; // OPL for Prism (G12): IGR off by default on the Prism cards\n"),
        ("    if (lsnCount == 0)\n        lsnCount = (u32)(totalBytes / 2048);\n",
         "    if (lsnCount == 0 && (fd = open(path, O_RDONLY, 0666)) >= 0) { // OPL for Prism (G12): a raw CD image\n"
         "        u8 s[16];\n\n"
         "        if (read(fd, s, 16) == 16 && sbIsRawCd(s))\n            lsnCount = (u32)(totalBytes / 2352);\n"
         "        close(fd);\n    }\n"
         "    if (lsnCount == 0)\n        lsnCount = (u32)(totalBytes / 2048);\n"),
        # SPLIT IMAGES (12-01, a session; Bananafuzzbuddy: "make Prism OPL better than OPL"). Prism writes a game too big for one
        # FAT32 file as parts <name>.iso.0, .1, ... of 0xFFFF0000 bytes, at most 16 (lr/app/src/ripcore.h RC_PART_MAX,
        # RC_PARTS_MAX), as Cobra and webMAN do. On the Prism card such a set is one game: listed by its part 0 under
        # the whole's name, format ISO with parts > 1; part i's path is the whole's path + ".i" (sbCreatePath_name).
        # In game, bdmLaunchGame already chains every part's fragments into one list; each part is cut to its own size
        # there (bdmsupport.c, below). Other devices: stock (gSbReadOnly gates the listing).
        ("            int NameLen;\n            int format = isValidIsoName(dirent->d_name, &NameLen);\n",
         "            int NameLen, split = 0;\n"
         "            char nm[256]; // OPL for Prism: the name used below; a split set's part 0 goes by its whole's name\n"
         "            size_t dl = strlen(dirent->d_name);\n\n"
         "            snprintf(nm, sizeof(nm), \"%s\", dirent->d_name);\n"
         "            if (gSbReadOnly && dl > 6 && dl < sizeof(nm) && (!strcasecmp(&nm[dl - 6], \".iso.0\") || !strcasecmp(&nm[dl - 6], \".bin.0\"))) {\n"
         "                nm[dl - 2] = '\\0';\n"
         "                split = 1;\n"
         "            }\n"
         "            int format = isValidIsoName(nm, &NameLen);\n"),
        ("                strncpy(game->name, &dirent->d_name[GAME_STARTUP_MAX], NameLen);\n",
         "                strncpy(game->name, &nm[GAME_STARTUP_MAX], NameLen);\n"),
        ("                strncpy(game->startup, dirent->d_name, GAME_STARTUP_MAX - 1);\n",
         "                strncpy(game->startup, nm, GAME_STARTUP_MAX - 1);\n"),
        ("                strncpy(game->extension, &dirent->d_name[GAME_STARTUP_MAX + NameLen], sizeof(game->extension) - 1);\n",
         "                strncpy(game->extension, &nm[GAME_STARTUP_MAX + NameLen], sizeof(game->extension) - 1);\n"),
        ("            } else if (cacheLoaded && queryISOGameListCache(&cache, &cachedGInfo, dirent->d_name) == 0) {\n",
         "            } else if (!split && cacheLoaded && queryISOGameListCache(&cache, &cachedGInfo, dirent->d_name) == 0) {\n"),
        ("                strncpy(game->name, dirent->d_name, NameLen);\n",
         "                strncpy(game->name, nm, NameLen);\n"),
        ("                strncpy(game->extension, &dirent->d_name[NameLen], sizeof(game->extension) - 1);\n",
         "                strncpy(game->extension, &nm[NameLen], sizeof(game->extension) - 1);\n"),
        ("            game->format = format;\n            game->sizeMB = 0;\n",
         "            game->format = format;\n            game->sizeMB = 0;\n"
         "            if (split) { // OPL for Prism: count the parts that follow part 0 (at most 16, as Prism writes them)\n"
         "                char pp[256];\n"
         "                struct stat pst;\n\n"
         "                while (game->parts < 16) {\n"
         "                    snprintf(pp, sizeof(pp), \"%s/%s.%d\", path, nm, game->parts);\n"
         "                    if (stat(pp, &pst) != 0)\n                        break;\n"
         "                    game->parts++;\n"
         "                }\n"
         "                printf(\"OPL for Prism: split image %s, %d parts\\n\", nm, game->parts);\n"
         "            }\n"),
        ("            break;\n    }\n}\n\nvoid sbCreatePath(",
         "            break;\n    }\n"
         "    if (game->format != GAME_FORMAT_USBLD && game->parts > 1) { // OPL for Prism: part <part> of a split set\n"
         "        size_t l = strlen(path);\n\n"
         "        snprintf(path + l, 256 - l, \".%d\", part);\n"
         "    }\n"
         "}\n\nvoid sbCreatePath("),
        ("    if (game->sizeMB == 0) {\n        char gamepath[256];\n\n        if (game->format == GAME_FORMAT_ISO) {\n",
         "    if (game->sizeMB == 0) {\n        char gamepath[256];\n\n"
         "        if (game->format != GAME_FORMAT_USBLD && game->parts > 1) { // OPL for Prism: a split set = its parts\n"
         "            int part;\n\n"
         "            for (part = 0; part < game->parts; part++) {\n"
         "                sbCreatePath(game, gamepath, prefix, sep, part);\n"
         "                if (stat(gamepath, &st) == 0)\n"
         "                    game->sizeMB += (st.st_size >> 20);\n"
         "            }\n"
         "        } else if (game->format == GAME_FORMAT_ISO) {\n"),
    ],
    # G12: the game settings screen shows a Prism-card game's default (Mode 6, above) and keeps an explicit "none"
    "src/guigame.c": [
        ("    compatMode = 0;\n    configGetInt(configSet, CONFIG_ITEM_COMPAT, &compatMode);\n",
         "    compatMode = 0;\n"
         "    if (!configGetInt(configSet, CONFIG_ITEM_COMPAT, &compatMode) && configSet->filename &&\n"
         "        strstr(configSet->filename, \"/PRISMCFG/\"))\n"
         "        compatMode = COMPAT_MODE_6; // OPL for Prism (G12): IGR off by default on the Prism cards\n"),
        ("    if (compatMode != 0)\n        result = configSetInt(configSet, CONFIG_ITEM_COMPAT, compatMode);\n",
         "    if (compatMode != 0 || (configSet->filename && strstr(configSet->filename, \"/PRISMCFG/\"))) // OPL for Prism: 0 kept\n"
         "        result = configSetInt(configSet, CONFIG_ITEM_COMPAT, compatMode);\n"),
    ],
    # G12: isofs (the iso: mount the menu reads SYSTEM.CNF through) reads a raw CD image's 2048 data bytes per sector
    "modules/isofs/isofs.c": [
        ("static int (*cdEmuRead)(u32 lsn, unsigned int count, void *buffer) = &cdEmuReadRaw;\n",
         "// OPL for Prism (G12): a raw CD image: sector lsn's data at lsn x 2352 + bin_hdr (16 mode 1, 24 mode 2 form 1)\n"
         "static u32 bin_hdr;\n\n"
         "static int cdEmuReadBin(u32 lsn, unsigned int count, void *buffer)\n{\n"
         "    u8 *p = buffer;\n\n"
         "    for (; count > 0; count--, lsn++, p += 2048) {\n"
         "        lseek(MountPoint.fd, (int)(lsn * 2352u + bin_hdr), SEEK_SET);\n"
         "        if (read(MountPoint.fd, p, 2048) != 2048)\n            return -EIO;\n"
         "    }\n"
         "    return 0;\n}\n\n"
         "static int (*cdEmuRead)(u32 lsn, unsigned int count, void *buffer) = &cdEmuReadRaw;\n"),
        ("    } else {\n        cdEmuRead = &cdEmuReadRaw;\n        return 0;\n    }\n}\n",
         "    } else {\n        u8 s[16];\n        int i, raw;\n\n"
         "        cdEmuRead = &cdEmuReadRaw;\n"
         "        // OPL for Prism (G12): a raw CD image (sync 00 FF x10 00, MSF 00:02:00, mode 1 or 2)\n"
         "        longLseek(fd, 0);\n"
         "        raw = read(fd, s, 16) == 16 && !s[0] && !s[11] && !s[12] && s[13] == 2 && !s[14] && (s[15] == 1 || s[15] == 2);\n"
         "        for (i = 1; raw && i < 11; i++)\n            raw = s[i] == 0xff;\n"
         "        if (raw) {\n            bin_hdr = s[15] == 1 ? 16 : 24;\n            cdEmuRead = &cdEmuReadBin;\n        }\n"
         "        return 0;\n    }\n}\n"),
    ],
    # G12: in game, cdvdman reads a raw CD image too: found by the first read's probe (as a ZSO is), then every sector's
    # 2048 data bytes are copied out of whole 2048-byte file sectors read into a bounce buffer
    "modules/iopcore/cdvdman/cdvdman.c": [
        ("static int probed = 0;\nstatic int ProbeZSO(u8 *buffer)\n{\n",
         "// OPL for Prism (G12): a raw CD image; at most 5 sectors per bounce (5 x 2352 + 2047 bytes fit 8 file sectors)\n"
         "#define BIN_BOUNCE 8\n"
         "static u8 *bin_bounce;\n"
         "static u32 bin_hdr;\n\n"
         "static int DeviceReadSectorsBin(u64 lsn, void *addr, unsigned int count)\n{\n"
         "    u8 *out = addr;\n\n"
         "    while (count > 0) {\n"
         "        u32 n = count > 5 ? 5 : count, b0 = (u32)lsn * 2352u + bin_hdr, in = b0 & 2047, i;\n"
         "        u32 nfs = (in + (n - 1) * 2352u + 2048u + 2047u) >> 11;\n"
         "        int r = DeviceReadSectors(b0 >> 11, bin_bounce, nfs);\n\n"
         "        if (r != SCECdErNO)\n            return r;\n"
         "        for (i = 0; i < n; i++)\n            memcpy(out + i * 2048, bin_bounce + in + i * 2352u, 2048);\n"
         "        out += n * 2048;\n        lsn += n;\n        count -= n;\n"
         "    }\n"
         "    return SCECdErNO;\n}\n\n"
         "static int probed = 0;\nstatic int ProbeZSO(u8 *buffer)\n{\n"),
        ("        DeviceReadSectorsPtr = &DeviceReadSectorsCompressed;\n    }\n    return 1;\n}\n",
         "        DeviceReadSectorsPtr = &DeviceReadSectorsCompressed;\n"
         "    } else if (!buffer[0] && !buffer[11] && !buffer[12] && buffer[13] == 2 && !buffer[14] &&\n"
         "               (buffer[15] == 1 || buffer[15] == 2)) {\n"
         "        int i, raw = 1;\n\n"
         "        for (i = 1; i < 11; i++)\n            if (buffer[i] != 0xff)\n                raw = 0;\n"
         "        if (raw) { // OPL for Prism (G12): a raw CD image\n"
         "            bin_hdr = buffer[15] == 1 ? 16 : 24;\n"
         "            bin_bounce = AllocSysMemory(ALLOC_FIRST, BIN_BOUNCE * 2048, NULL);\n"
         "            if (bin_bounce)\n                DeviceReadSectorsPtr = &DeviceReadSectorsBin;\n"
         "        }\n"
         "    }\n    return 1;\n}\n"),
    ],
    "include/extern_irx.h": [
        ("IMPORT_BIN2C(mx4sio_bd_irx);\n", "IMPORT_BIN2C(mx4sio_bd_irx);\nIMPORT_BIN2C(prism_bd_irx);\nIMPORT_BIN2C(prism_bd_ig_irx);\n"),
    ],
    # ---- OPL-G3: launching a game from the Prism device (BDM_PRS_MODE, the in-game prism_bd_ig.irx) ----
    "ee_core/include/ee_core.h": [
        ("    ETH_MODE,\n    HDD_MODE,\n};\n", "    ETH_MODE,\n    HDD_MODE,\n    BDM_PRS_MODE, // OPL for Prism\n};\n"),
    ],
    "ee_core/include/modules.h": [
        ("    // mx4sio mode modules\n    OPL_MODULE_ID_MX4SIOBD,\n",
         "    // mx4sio mode modules\n    OPL_MODULE_ID_MX4SIOBD,\n\n"
         "    // OPL for Prism: the card in Prism's reader (in-game build of prism_bd)\n    OPL_MODULE_ID_PRISMBD,\n"),
    ],
    "ee_core/src/main.c": [
        ("    else if (!_strncmp(config->GameModeDesc, \"ETH_MODE\", 8))\n",
         "    else if (!_strncmp(config->GameModeDesc, \"BDM_PRS_MODE\", 12))\n        config->GameMode = BDM_PRS_MODE;\n"
         "    else if (!_strncmp(config->GameModeDesc, \"ETH_MODE\", 8))\n"),
    ],
    "ee_core/src/iopmgr.c": [
        ("        case BDM_M4S_MODE:\n            LoadOPLModule(OPL_MODULE_ID_MX4SIOBD, 0, 0, NULL);\n            break;\n",
         "        case BDM_M4S_MODE:\n            LoadOPLModule(OPL_MODULE_ID_MX4SIOBD, 0, 0, NULL);\n            break;\n"
         "        case BDM_PRS_MODE:\n            LoadOPLModule(OPL_MODULE_ID_PRISMBD, 0, 0, NULL);\n            break;\n"),
    ],
    "src/system.c": [
        ("#define CORE_IRX_MX4SIO 0x100\n", "#define CORE_IRX_MX4SIO 0x100\n#define CORE_IRX_PRISM  0x200 // OPL for Prism\n"),
        ("    else if (!strcmp(mode_str, \"BDM_ATA_MODE\"))\n        modules |= CORE_IRX_HDD;\n",
         "    else if (!strcmp(mode_str, \"BDM_PRS_MODE\"))\n        modules |= CORE_IRX_PRISM;\n"
         "    else if (!strcmp(mode_str, \"BDM_ATA_MODE\"))\n        modules |= CORE_IRX_HDD;\n"),
        ("    if (modules & CORE_IRX_MX4SIO) {\n        irxptr_tab[modcount].info = size_mx4sio_bd_irx | SET_OPL_MOD_ID(OPL_MODULE_ID_MX4SIOBD);\n"
         "        irxptr_tab[modcount++].ptr = (void *)&mx4sio_bd_irx;\n    }\n",
         "    if (modules & CORE_IRX_MX4SIO) {\n        irxptr_tab[modcount].info = size_mx4sio_bd_irx | SET_OPL_MOD_ID(OPL_MODULE_ID_MX4SIOBD);\n"
         "        irxptr_tab[modcount++].ptr = (void *)&mx4sio_bd_irx;\n    }\n"
         "    if (modules & CORE_IRX_PRISM) {\n        irxptr_tab[modcount].info = size_prism_bd_ig_irx | SET_OPL_MOD_ID(OPL_MODULE_ID_PRISMBD);\n"
         "        irxptr_tab[modcount++].ptr = (void *)&prism_bd_ig_irx;\n    }\n"),
        # PADEMU (12-01, Bananafuzzbuddy: "make stock OPL PADEMU work with any ps3 USB device and the dualshock 4"): on a PS3 the
        # Bluetooth radio belongs to the emulator (its bluetooth LDD binds 054C:0267, lr/re_notes/ps2emu_usb_pad_classes),
        # so PADEMU's Bluetooth build can never see a pad there. A Prism-card game always gets the USB build.
        ("        if (gPadEmuSettings & 0xFF) {\n            irxptr_tab[modcount].info = size_bt_pademu_irx",
         "        if ((gPadEmuSettings & 0xFF) && !(modules & CORE_IRX_PRISM)) { // OPL for Prism: USB PADEMU on a PS3\n"
         "            irxptr_tab[modcount].info = size_bt_pademu_irx"),
    ],
    # PADEMU's USB driver (12-01, Bananafuzzbuddy: "make stock OPL PADEMU work with any ps3 USB device and the dualshock 4").
    # The PS3's PS2 emulator keeps DS3s for itself and passes every other USB device it does not know to the PS2 side
    # untouched (lr/re_notes/ps2emu_usb_pad_classes_2026-12-01.md: DS4s, PS3 guitars and drums arrive as raw HID
    # devices, two at most, one per PS2 USB port). Stock ds34usb takes DS3, DS4 and two guitar ids only, and refuses any
    # device without an interrupt OUT endpoint. Now: any HID pad (class 3, not a boot keyboard / mouse) that is not one
    # of the PS2 games' own USB devices (the emulator's classifier list) is a PS2 pad, read as the PS3 HID gamepad
    # report (Square Cross Circle Triangle L1 R1 L2 R2 Select Start L3 R3 PS, hat, LX LY RX RY: the layout stock's own
    # ds3guitarreport uses); OUT is needed only by the DS3 / DS4; outEndp starts at -1 (stock left it 0, so a first
    # DS3 / DS4 sent its LEDs / rumble to pipe 0); a pad with no output no longer waits 200 ms per rumble update.
    "modules/pademu/ds34usb.h": [
        ("#define GUITAR_RB 3\n",
         "#define GUITAR_RB 3\n#define GAMEPAD_PS3 4 // OPL for Prism: any other PS3 USB pad or instrument (the PS3 HID gamepad report)\n"),
    ],
    "include/ds34common.h": [
        ("void translate_pad_guitar(const struct ds3guitarreport *in, struct ds2report *out, uint8_t guitar_hero_format);\n",
         "void translate_pad_guitar(const struct ds3guitarreport *in, struct ds2report *out, uint8_t guitar_hero_format);\n\n"
         "// OPL for Prism: the PS3 HID gamepad report (buttons Square Cross Circle Triangle L1 R1 L2 R2 Select Start L3 R3 PS in\n"
         "// bits 0-12, a hat, then LX LY RX RY) into a DualShock 2 report\n"
         "void translate_pad_ps3hid(const uint8_t *in, struct ds2report *out);\n"),
    ],
    "modules/pademu/ds34common.c": [
        ("void translate_pad_ds3(const struct ds3report *in, struct ds2report *out, u8 pressure_emu)\n",
         "void translate_pad_ps3hid(const uint8_t *in, struct ds2report *out) // OPL for Prism\n{\n"
         "    static const u8 dpad_mapping[] = {\n"
         "        (DS2ButtonUp),\n        (DS2ButtonUp | DS2ButtonRight),\n        (DS2ButtonRight),\n"
         "        (DS2ButtonDown | DS2ButtonRight),\n        (DS2ButtonDown),\n        (DS2ButtonDown | DS2ButtonLeft),\n"
         "        (DS2ButtonLeft),\n        (DS2ButtonUp | DS2ButtonLeft),\n        0,\n    };\n"
         "    u16 b = in[0] | (in[1] << 8);\n"
         "    u8 hat = in[2] > DS4DpadDirectionReleased ? DS4DpadDirectionReleased : in[2];\n\n"
         "    out->nButtonStateL = ~(((b >> 8) & 1) | ((b >> 10) & 1) << 1 | ((b >> 11) & 1) << 2 | ((b >> 9) & 1) << 3 | dpad_mapping[hat]);\n"
         "    out->nButtonStateH = ~(((b >> 6) & 1) | ((b >> 7) & 1) << 1 | ((b >> 4) & 1) << 2 | ((b >> 5) & 1) << 3 |\n"
         "                           ((b >> 3) & 1) << 4 | ((b >> 2) & 1) << 5 | ((b >> 1) & 1) << 6 | (b & 1) << 7);\n\n"
         "    out->LeftStickX = in[3];\n    out->LeftStickY = in[4];\n    out->RightStickX = in[5];\n    out->RightStickY = in[6];\n\n"
         "    out->PressureRight = out->nRight ? 0 : 255;\n    out->PressureLeft = out->nLeft ? 0 : 255;\n"
         "    out->PressureUp = out->nUp ? 0 : 255;\n    out->PressureDown = out->nDown ? 0 : 255;\n"
         "    out->PressureTriangle = out->nTriangle ? 0 : 255;\n    out->PressureCircle = out->nCircle ? 0 : 255;\n"
         "    out->PressureCross = out->nCross ? 0 : 255;\n    out->PressureSquare = out->nSquare ? 0 : 255;\n"
         "    out->PressureL1 = out->nL1 ? 0 : 255;\n    out->PressureR1 = out->nR1 ? 0 : 255;\n"
         "    out->PressureL2 = out->nL2 ? 0 : 255;\n    out->PressureR2 = out->nR2 ? 0 : 255;\n}\n\n"
         "void translate_pad_ds3(const struct ds3report *in, struct ds2report *out, u8 pressure_emu)\n"),
    ],
    "modules/pademu/ds34usb.c": [
        ("int usb_probe(int devId)\n{\n",
         "// OPL for Prism: the PS2 games' own USB devices (the PS3 emulator's classifier list: EyeToy, Buzz!, wheels, GunCon,\n"
         "// headsets, ...): PADEMU leaves them to the game\n"
         "static int prism_native_ps2_usb(u16 vid, u16 pid)\n{\n"
         "    switch (vid) {\n"
         "        case 0x054C: case 0x046D: case 0x0B49: case 0x0B9A: case 0x0AE4: case 0x06D3:\n"
         "        case 0x0EED: case 0x0507: case 0x056E: case 0x1C06: case 0x0556:\n"
         "            return 1;\n"
         "        case 0x0F0D:\n            return pid == 0x0004;\n"
         "    }\n    return 0;\n}\n\n"
         "// OPL for Prism: a HID interface (class 3, subclass 0: not a boot keyboard / mouse) with an interrupt IN endpoint, on a\n"
         "// device that is not a PS2 game's own: a PS3 USB pad or instrument. With in != NULL, also its interrupt endpoints.\n"
         "static int prism_ps3_hid(int devId, UsbDeviceDescriptor *device, UsbEndpointDescriptor **in, UsbEndpointDescriptor **out)\n{\n"
         "    UsbConfigDescriptor *config;\n"
         "    u8 *p, *q, *end;\n"
         "    int hid = 0;\n\n"
         "    if (in)\n        *in = NULL;\n"
         "    if (out)\n        *out = NULL;\n"
         "    if (prism_native_ps2_usb(device->idVendor, device->idProduct))\n        return 0;\n"
         "    config = (UsbConfigDescriptor *)UsbGetDeviceStaticDescriptor(devId, device, USB_DT_CONFIG);\n"
         "    if (config == NULL)\n        return 0;\n"
         "    p = (u8 *)config;\n"
         "    end = p + (p[2] | (p[3] << 8));\n"
         "    // 12-03: a device with an AUDIO interface (class 1: a headset dongle, a USB mic) is not a pad. Gaming-headset\n"
         "    // dongles carry a HID interface for their buttons (Turtle Beach 10F5:21B1: vendor HID first, then audio) and\n"
         "    // would take a pad slot. The whole configuration is read first: the HID interface can come before the audio one\n"
         "    for (q = p; q + 2 <= end && q[0] >= 2 && q + q[0] <= end; q += q[0])\n"
         "        if (q[1] == USB_DT_INTERFACE && q[0] >= 9 && q[5] == 0x01) // USB_CLASS_AUDIO\n"
         "            return 0;\n"
         "    while (p + 2 <= end && p[0] >= 2 && p + p[0] <= end) {\n"
         "        if (p[1] == USB_DT_INTERFACE && p[0] >= 9)\n"
         "            hid = p[5] == USB_CLASS_HID && p[6] == 0;\n"
         "        else if (p[1] == USB_DT_ENDPOINT && p[0] >= 7 && hid && (p[3] & 3) == USB_ENDPOINT_XFER_INT) {\n"
         "            if ((p[2] & USB_ENDPOINT_DIR_MASK) == USB_DIR_IN) {\n"
         "                if (in == NULL)\n                    return 1;\n"
         "                if (*in == NULL)\n                    *in = (UsbEndpointDescriptor *)p;\n"
         "            } else if (out && *out == NULL)\n"
         "                *out = (UsbEndpointDescriptor *)p;\n"
         "        }\n"
         "        p += p[0];\n"
         "    }\n"
         "    return in && *in != NULL;\n}\n\n"
         "int usb_probe(int devId)\n{\n"),
        ("    if (device->idVendor == DS34_VID && (device->idProduct == DS3_PID || device->idProduct == DS4_PID || device->idProduct == DS4_PID_SLIM))\n"
         "        return 1;\n\n    return 0;\n}\n",
         "    if (device->idVendor == DS34_VID && (device->idProduct == DS3_PID || device->idProduct == DS4_PID || device->idProduct == DS4_PID_SLIM))\n"
         "        return 1;\n\n"
         "    // OPL for Prism: any other PS3 USB pad or instrument (the PS3's PS2 emulator passes them to the PS2 side untouched)\n"
         "    if (prism_ps3_hid(devId, device, NULL, NULL))\n        return 1;\n\n"
         "    return 0;\n}\n"),
        ("    } else {\n        ds34pad[pad].type = DS4;\n        epCount = 20; // ds4 v2 returns interface->bNumEndpoints as 0\n    }\n",
         "    } else if (device->idVendor != DS34_VID) {\n"
         "        // OPL for Prism: any other PS3 USB pad or instrument: its HID interface's interrupt endpoints (IN is enough)\n"
         "        UsbEndpointDescriptor *in, *out;\n\n"
         "        ds34pad[pad].type = GAMEPAD_PS3;\n"
         "        prism_ps3_hid(devId, device, &in, &out);\n"
         "        if (in)\n            ds34pad[pad].interruptEndp = UsbOpenEndpointAligned(devId, in);\n"
         "        if (out)\n            ds34pad[pad].outEndp = UsbOpenEndpointAligned(devId, out);\n"
         "        epCount = 0;\n"
         "    } else {\n        ds34pad[pad].type = DS4;\n        epCount = 20; // ds4 v2 returns interface->bNumEndpoints as 0\n    }\n"),
        ("    do {\n        if (endpoint->bmAttributes == USB_ENDPOINT_XFER_INT) {\n",
         "    if (ds34pad[pad].type != GAMEPAD_PS3) // OPL for Prism: that one's endpoints are open already\n"
         "    do {\n        if (endpoint->bmAttributes == USB_ENDPOINT_XFER_INT) {\n"),
        ("    if (ds34pad[pad].interruptEndp < 0 || ds34pad[pad].outEndp < 0) {\n",
         "    // OPL for Prism: only the DS3 / DS4 need an OUT endpoint (LEDs, rumble); a guitar or other pad may have none\n"
         "    if (ds34pad[pad].interruptEndp < 0 || (ds34pad[pad].outEndp < 0 && ds34pad[pad].type <= DS4)) {\n"),
        ("    ds34usb_device *pad = &ds34pad[pad_idx];\n",
         "    ds34usb_device *pad = &ds34pad[pad_idx];\n"
         "    if (pad->type == GAMEPAD_PS3) { // OPL for Prism: the PS3 HID gamepad report\n"
         "        translate_pad_ps3hid(data, &pad->ds2);\n"
         "        padMacroPerform(&pad->ds2, (data[1] >> 4) & 1);\n"
         "        return;\n    }\n"),
        ("static int LEDRumble(u8 *led, u8 lrum, u8 rrum, int pad)\n{\n    int ret = 0;\n",
         "static int LEDRumble(u8 *led, u8 lrum, u8 rrum, int pad)\n{\n"
         "    int ret = -1; // OPL for Prism: no transfer (a guitar or other pad) = nothing to wait for\n"),
        ("        ds34pad[pad].interruptEndp = -1;\n        ds34pad[pad].enabled = (pads >> pad) & 1;\n",
         "        ds34pad[pad].interruptEndp = -1;\n"
         "        ds34pad[pad].outEndp = -1; // OPL for Prism: stock left it 0, a valid pipe id\n"
         "        ds34pad[pad].enabled = (pads >> pad) & 1;\n"),
    ],
    "Makefile": [
        ("bdm.o bdmfs_fatfs.o usbmass_bd.o iLinkman.o IEEE1394_bd.o mx4sio_bd.o \\\n",
         "bdm.o bdmfs_fatfs.o usbmass_bd.o iLinkman.o IEEE1394_bd.o mx4sio_bd.o prism_bd.o prism_bd_ig.o \\\n"),
        ("modules/bdmevent/bdmevent.irx: modules/bdmevent\n\t$(MAKE) -C $<\n",
         "modules/bdmevent/bdmevent.irx: modules/bdmevent\n\t$(MAKE) -C $<\n\n"
         "# OPL for Prism\nmodules/prism_bd/prism_bd.irx: modules/prism_bd\n\t$(MAKE) -C $<\n\n"
         "$(EE_ASM_DIR)prism_bd.c: modules/prism_bd/prism_bd.irx | $(EE_ASM_DIR)\n\t$(BIN2C) $< $@ $(*F)_irx\n\n"
         "modules/prism_bd_ig/prism_bd_ig.irx: modules/prism_bd_ig\n\t$(MAKE) -C $<\n\n"
         "$(EE_ASM_DIR)prism_bd_ig.c: modules/prism_bd_ig/prism_bd_ig.irx | $(EE_ASM_DIR)\n\t$(BIN2C) $< $@ $(*F)_irx\n"),
    ],
}

new = {}
# PRISM_NO_MODE6=1 (an A/B bench build only): leave out G12's Mode 6 default, i.e. the 11-30 21:32 console build's code
if os.environ.get("PRISM_NO_MODE6"):
    EDITS = {k: [e for e in v if "IGR off by default" not in e[1] and "0 kept" not in e[1]] for k, v in EDITS.items()}
# PRISM_PADEMU_BISECT=x1|x2 (console bisect builds only, 12-01: upstream PADEMU froze Bully's start on the E01 with no USB
# device; with PADEMU off it starts). With PADEMU on, ee_core adds usbd (iopmgr.c "PADEMU_ARG"), OPL's own SIO2MAN (in
# the irx table only with PADEMU / VMC / MX4SIO; the game's is faked) and pademu.irx after the 2nd IOP reboot.
#   x1: PADEMU on, but pademu.irx never loaded            -> starts = pademu.irx is the culprit
#   x2: x1 and no usbd either (only SIO2MAN + fakes left)   -> starts (and x1 froze) = usbd; froze too = SIO2MAN / fakes
# 12-02 on the E01: x1 STARTED Bully and the same session's control (p1, pademu.irx loaded) FROZE, so it is pademu.irx.
# The y builds cut inside pademu.irx (each keeps it loaded, PADEMU on):
#   y1: resident, but no sio2 hook installed (no loadcore / sio2man export hooks)  -> froze = loading / residency
#   y2: hooks installed, every transfer passed straight to sio2man                 -> froze = the hook mechanism
#   y3: emulation answers the port, the pad driver (ds34usb) is never started      -> froze = the emulation path;
#       started = the pad driver's start/use inside the padman thread (CreateMutex, UsbRegisterDriver, WaitSema)
# Order on the console: y2 first; y2 froze -> y1; y2 started -> y3.
# Console 12-02: y2 STARTED, y3 FROZE. In every console run no USB pad drove pademu, so port 1 (PadEmuSettings 256 >> 8
# = ports 0x01) was answered "no controller": all-zero data with an OK status (pademu_cmd, not a real empty port).
#   y4: no pad driver; every enabled port answers as a CONNECTED pad, nothing pressed -> started = the zero answer hangs;
#       froze = answering a port in software at all hangs on gxemu
#   z1: (fix candidate) a port is emulated only while its USB pad RUNS; otherwise the real SIO2 answers (y2's path)
# Console 12-02: y4 FROZE too, so it is not the zero answer. Left in the emulation path: for a two-port transfer with ONE
# port emulated, stock rewrites that port's command byte to 0x00 and still sends the transfer to the real SIO2 (to keep
# the real pad quiet). A real PS2 ignores a 0x00 device; gxemu's SIO2 may never complete such a transfer.
#   y5: y4, but the real transfer goes out as the game sent it, and pademu then overwrites the emulated port's answer
#       -> started = the 0x00 command byte hangs gxemu; froze = the software answer itself (status words, timing)
#   z2: z1 + y5's change (the fix candidate if y5 starts)
_bisect = os.environ.get("PRISM_PADEMU_BISECT", "")
# 12-02: the default build carries z5's PADEMU changes (console PASS: Bully with a DS4 by cable on the E01), with
# stock LED colours and no bisect markers. PRISM_PADEMU_STOCK=1 builds stock PADEMU (for an A/B on the console).
_prod = _bisect == "" and not os.environ.get("PRISM_PADEMU_STOCK")
_mark = _bisect in ("z4", "w2", "w3", "z5") or _prod   # the light: red at configure, GREEN at the first report (12-02: p2 without these FROZE; z5 with them played 2/2)
# Console 12-02: y5 STARTED (the 0x00 command byte is the black-screen hang). z2 with the DS4 by cable got to Bully's
# intro and stopped there. Stock ds34usb waits inside the game's pad poll (each poll: a report read + up to 200 ms).
#   z3: z2 + a driver that never waits in the poll: the report read runs in the background (own buffer per pad) and the
#       poll returns the latest report; LED / rumble writes are sent without waiting (own buffer per pad)
if _bisect not in ("", "x1", "x2", "y1", "y2", "y3", "y4", "y5", "z1", "z2", "z3", "z4", "w2", "w3", "z5"):
    raise SystemExit("PRISM_PADEMU_BISECT must be x1, x2, y1, y2, y3, y4, y5, z1, z2, z3, z4, w2, w3 or z5")
if _bisect[:1] in ("y", "z", "w") or _prod:
    EDITS.setdefault("modules/pademu/pademu.c", [])
if _bisect in ("y4", "y5"):
    EDITS["modules/pademu/pademu.c"].append(
        ("static u8 mtap_port = 0;\n",
         "static u8 mtap_port = 0;\n\n"
         "// OPL for Prism BISECT y4: no pad driver; every enabled port answers as a connected pad with nothing pressed\n"
         "static int y4_init(u8 pads, u8 options) { (void)pads; (void)options; return 1; }\n"
         "static int y4_status(int port) { (void)port; return PAD_STATE_RUNNING; }\n"
         "static int y4_data(u8 *dst, int size, int port)\n{\n    u8 d[18];\n\n    (void)port;\n"
         "    if (size <= 0)\n        return 0;\n    mips_memset(d, 0, sizeof(d));\n    d[0] = 0xFF;\n    d[1] = 0xFF;\n"
         "    mips_memset(&d[2], 0x7F, 4);\n    mips_memcpy(dst, d, size < 18 ? size : 18);\n    return 0;\n}\n"
         "static void y4_rumble(u8 l, u8 r, int port) { (void)l; (void)r; (void)port; }\n"
         "static int y4_model(int port) { (void)port; return 3; } // MODEL_PS2 in ds34usb.h; BT's macro is 3\n"
         "static void y4_mode(int mode, int lock, int port) { (void)mode; (void)lock; (void)port; }\n"
         "static void y4_reset(void) { }\n"
         "#undef PAD_INIT\n#undef PAD_GET_STATUS\n#undef PAD_RESET\n#undef PAD_GET_DATA\n#undef PAD_GET_MODEL\n"
         "#undef PAD_SET_RUMBLE\n#undef PAD_SET_MODE\n"
         "#define PAD_INIT y4_init\n#define PAD_GET_STATUS y4_status\n#define PAD_RESET y4_reset\n"
         "#define PAD_GET_DATA y4_data\n#define PAD_GET_MODEL y4_model\n#define PAD_SET_RUMBLE y4_rumble\n"
         "#define PAD_SET_MODE y4_mode\n"))
if _bisect in ("z1", "z2", "z3", "z4", "w2", "w3", "z5") or _prod:
    # the hook (and pademu()'s split of a two-port transfer) asks prism_en[], refreshed on every pad command
    _pc = open(os.path.join(tree, "modules/pademu/pademu.c"), encoding="utf-8", newline="").read()
    _sig = "void pademu_hookSio2man(sio2_transfer_data_t *td, Sio2McProc sio2proc)\n{\n"
    _a = _pc.index(_sig)
    _b = _pc.index("void pademu_setup(u8 ports, u8 vib)\n{", _a)   # the definition, not the prototype above
    _old = _pc[_a:_b]
    _new = _old
    for _f, _t in (("pad[0].enabled", "prism_en[0]"), ("pad[1].enabled", "prism_en[1]"),
                   ("pad[port1].enabled", "prism_en[port1]")):
        if _new.count(_f) < 1:
            raise SystemExit("z1: %s not in the hook" % _f)
        _new = _new.replace(_f, _t)
    _pl = "        } else if (td->in[0] == 0x01) {\n"
    if _new.count(_pl) != 1:
        raise SystemExit("z1: pad command branch not found once")
    _new = _new.replace(_pl, _pl + "            prism_pads_live(); // OPL for Prism\n")
    _new = ("// OPL for Prism (z1): a port is emulated only while its USB pad runs. Otherwise the real SIO2 answers (on a PS3:\n"
            "// the console's own pad on that port). Stock emulated an enabled port with or without a USB pad, and on the E01\n"
            "// any emulated answer froze Bully's start (12-02 bisect: y2 pass-through started, y3 / y4 froze).\n"
            "static u8 prism_en[MAX_PORTS];\n\n"
            "static void prism_pads_live(void)\n{\n    int i;\n\n"
            "    if (!pad_inited)\n        pad_inited = PAD_INIT(pad_enable, pad_options);\n"
            "    for (i = 0; i < 2; i++)\n"
            "        prism_en[i] = pad[i].enabled && pad_inited && (PAD_GET_STATUS(i) & PAD_STATE_RUNNING);\n}\n\n") + _new
    EDITS["modules/pademu/pademu.c"] += [
        (_old, _new),
        ("            if (pad[0].enabled) {\n                in = td->in;\n",
         "            if (prism_en[0]) { // OPL for Prism (z1)\n                in = td->in;\n"),
        ("                if (pad[1].enabled) { // emulating ports 0 & 1\n",
         "                if (prism_en[1]) { // emulating ports 0 & 1 (OPL for Prism z1: only while its pad runs)\n"),
    ]
if _bisect in ("y5", "z2", "z3", "z4", "w2", "w3", "z5") or _prod:
    EDITS["modules/pademu/pademu.c"].append(
        ("                        td->in[ctrl] = 0x00;\n                        sio2proc(td);\n"
         "                        td->in[ctrl] = 0x01;\n                        sio2proc = pademu;\n",
         "                        // OPL for Prism (y5/z2): the real transfer goes out as the game sent it (stock set the\n"
         "                        // emulated port's command byte to 0x00 first); pademu() then overwrites that port's answer\n"
         "                        sio2proc(td);\n                        sio2proc = pademu;\n"))
if _bisect in ("z3", "z4", "w2", "w3", "z5") or _prod:
    _dc = open(os.path.join(tree, "modules/pademu/ds34usb.c"), encoding="utf-8", newline="").read()
    _ga = _dc.index("int ds34usb_get_data(u8 *dst, int size, int port)\n{\n")
    _gb = _dc.index("void ds34usb_set_mode(int mode, int lock, int port)\n{\n", _ga)
    EDITS["modules/pademu/ds34usb.c"] += [
        ("static u8 usb_buf[MAX_BUFFER_SIZE + 32] __attribute((aligned(4))) = {0};\n",
         "static u8 usb_buf[MAX_BUFFER_SIZE + 32] __attribute((aligned(4))) = {0};\n"
         "// OPL for Prism (z3): nothing waits inside the game's pad poll. Each pad has its own report and command buffers;\n"
         "// a report read runs in the background and the poll returns the latest report (stock waited for every read, up to\n"
         "// 200 ms, inside the poll).\n"
         "static u8 prism_rx_buf[MAX_PADS][MAX_BUFFER_SIZE + 32] __attribute((aligned(4)));\n"
         "static u8 prism_tx_buf[MAX_PADS][MAX_BUFFER_SIZE + 32] __attribute((aligned(4)));\n"
         "static volatile u8 prism_rx_busy[MAX_PADS], prism_tx_busy[MAX_PADS];\n"),
        ("    ds34pad[pad].status = DS34USB_STATE_DISCONNECTED;\n",
         "    ds34pad[pad].status = DS34USB_STATE_DISCONNECTED;\n"
         "    prism_rx_busy[pad] = 0; // OPL for Prism (z3)\n    prism_tx_busy[pad] = 0;\n"),
        ("static void usb_cmd_cb(int resultCode, int bytes, void *arg)\n{\n    int pad = (int)arg;\n",
         "static void usb_cmd_cb(int resultCode, int bytes, void *arg)\n{\n    int pad = (int)arg;\n\n"
         "    prism_tx_busy[pad] = 0; // OPL for Prism (z3)\n"),
        # LEDRumble builds each command in its pad's own buffer (a local that shadows the shared one)
        ("    int ret = -1; // OPL for Prism: no transfer (a guitar or other pad) = nothing to wait for\n",
         "    int ret = -1; // OPL for Prism: no transfer (a guitar or other pad) = nothing to wait for\n"
         "    u8 *usb_buf = prism_tx_buf[pad]; // OPL for Prism (z3): this pad's own command buffer\n"),
        ("    mips_memset(usb_buf, 0, sizeof(usb_buf));\n",
         "    mips_memset(usb_buf, 0, sizeof(prism_tx_buf[pad]));\n"),
        (_dc[_ga:_gb],
         "static void prism_rx_cb(int resultCode, int bytes, void *arg)\n{\n    int pad = (int)arg;\n\n"
         "    if (resultCode == USB_RC_OK && bytes > 0)\n        readReport(prism_rx_buf[pad], pad);\n"
         "    prism_rx_busy[pad] = 0;\n}\n\n"
         "// OPL for Prism (z3): never waits. Starts the next report read if none is running, returns the latest report, and\n"
         "// sends an LED / rumble change without waiting for it\n"
         "int ds34usb_get_data(u8 *dst, int size, int port)\n{\n    int ret;\n\n"
         "    WaitSema(ds34pad[port].sema);\n\n"
         "    if (!prism_rx_busy[port] && ds34pad[port].interruptEndp >= 0) {\n"
         "        prism_rx_busy[port] = 1;\n"
         "        if (UsbInterruptTransfer(ds34pad[port].interruptEndp, prism_rx_buf[port], MAX_BUFFER_SIZE, prism_rx_cb,\n"
         "                                 (void *)port) != USB_RC_OK)\n"
         "            prism_rx_busy[port] = 0;\n    }\n\n"
         "    mips_memcpy(dst, ds34pad[port].data, size);\n"
         "    ret = ds34pad[port].analog_btn & 1;\n\n"
         "    if (ds34pad[port].update_rum && !prism_tx_busy[port]) {\n"
         "        prism_tx_busy[port] = 1;\n"
         "        if (LEDRumble(ds34pad[port].oldled, ds34pad[port].lrum, ds34pad[port].rrum, port) != USB_RC_OK)\n"
         "            prism_tx_busy[port] = 0;\n"
         "        ds34pad[port].update_rum = 0;\n    }\n\n"
         "    SignalSema(ds34pad[port].sema);\n\n    return ret;\n}\n\n"),
    ]
# z4 (12-02, after z3 also stopped at Bully's intro with the DS4): the driver runs in full (connect, configure, LED,
# reports read continuously from its own callback) but port 1 is NEVER handed to the DS4 (the real port keeps answering).
# The DS4's light shows how far it got: solid RED = configured (stock: blue, too close to the DS4's own idle blue),
# GREEN = its reports arrive. Plays -> the hand-over (or the DS4's data) stops the game; freezes -> the USB traffic does.
if _bisect in ("z4", "w2", "w3", "z5") or _prod:
    _z4 = [
        ("static volatile u8 prism_rx_busy[MAX_PADS], prism_tx_busy[MAX_PADS];\n",
         "static volatile u8 prism_rx_busy[MAX_PADS], prism_tx_busy[MAX_PADS];\n"
         "static volatile u8 prism_seen[MAX_PADS]; // z4: a report has arrived\n"
         "static void prism_rx_start(int pad);\n"),
        ("    } else if (ds34pad[pad].type == DS4) {\n        led[0] = rgbled_patterns[pad][1][0];\n"
         "        led[1] = rgbled_patterns[pad][1][1];\n        led[2] = rgbled_patterns[pad][1][2];\n",
         "    } else if (ds34pad[pad].type == DS4) {\n        led[0] = 0x7F; // OPL for Prism BISECT z4: RED = configured\n"
         "        led[1] = 0x00;\n        led[2] = 0x00;\n"),
        ("    ds34pad[pad].status |= DS34USB_STATE_RUNNING;\n",
         "    ds34pad[pad].status |= DS34USB_STATE_RUNNING;\n"
         "    prism_rx_start(pad); // OPL for Prism BISECT z4: read reports continuously from here on\n"),
        ("    if (resultCode == USB_RC_OK && bytes > 0)\n        readReport(prism_rx_buf[pad], pad);\n"
         "    prism_rx_busy[pad] = 0;\n}\n",
         "    if (resultCode == USB_RC_OK && bytes > 0) {\n        readReport(prism_rx_buf[pad], pad);\n"
         "        if (!prism_seen[pad]) { // OPL for Prism BISECT z4: the first report turns the DS4 GREEN\n"
         "            u8 led[4] = {0x00, 0x7F, 0x00, 0};\n\n"
         "            prism_seen[pad] = 1;\n            LEDRumble(led, 0, 0, pad);\n        }\n    }\n"
         "    prism_rx_busy[pad] = 0;\n"
         "    if (resultCode == USB_RC_OK && ds34pad[pad].interruptEndp >= 0) // z4: keep reading (stops on an error)\n"
         "        prism_rx_start(pad);\n}\n\n"
         "static void prism_rx_start(int pad)\n{\n"
         "    if (prism_rx_busy[pad] || ds34pad[pad].interruptEndp < 0)\n        return;\n"
         "    prism_rx_busy[pad] = 1;\n"
         "    if (UsbInterruptTransfer(ds34pad[pad].interruptEndp, prism_rx_buf[pad], MAX_BUFFER_SIZE, prism_rx_cb, (void *)pad)\n"
         "        != USB_RC_OK)\n        prism_rx_busy[pad] = 0;\n}\n"),
    ]
    if not _mark:   # the default build: stock LED colours, no first-report marker
        _z4 = [e for e in _z4 if "RED = configured" not in e[1]]
        _z4 = [(o, n.replace("static volatile u8 prism_seen[MAX_PADS]; // z4: a report has arrived\n", "")
                .replace("        if (!prism_seen[pad]) { // OPL for Prism BISECT z4: the first report turns the DS4 GREEN\n"
                         "            u8 led[4] = {0x00, 0x7F, 0x00, 0};\n\n"
                         "            prism_seen[pad] = 1;\n            LEDRumble(led, 0, 0, pad);\n        }\n", "")
                .replace("BISECT z4: read reports", "(z5): read reports")
                .replace("// z4: keep reading", "// OPL for Prism (z5): keep reading")) for o, n in _z4]
        if any("prism_seen" in n or "BISECT" in n for o, n in _z4):
            raise SystemExit("default PADEMU build: a bisect marker is left")
    EDITS["modules/pademu/ds34usb.c"] += _z4
if _bisect in ("z4", "w2", "w3"):
    EDITS["modules/pademu/pademu.c"].append(
        ("        prism_en[i] = pad[i].enabled && pad_inited && (PAD_GET_STATUS(i) & PAD_STATE_RUNNING);\n",
         "        prism_en[i] = 0; // OPL for Prism BISECT z4: never hand the port to the USB pad\n"))
# Console 12-02: z4 froze at the intro with the DS4 still blinking blue (never configured); x1 (usbd, no pademu) with the
# DS4 plugged played. So: ds34usb claiming the DS4, before its LED write. w-builds = z4 plus:
#   w3: no SET_CONFIGURATION (the PS3 configured the DS4 before passing it over): usb_config_set runs at once
#       -> plays + red/green = SET_CONFIGURATION hangs; freezes -> w2
#   w2: endpoints opened, then nothing more (no SET_CONFIGURATION, no LED, never running) -> freezes = opening them
_setcfg = "    UsbSetDeviceConfiguration(ds34pad[pad].controlEndp, config->bConfigurationValue, usb_config_set, (void *)pad);\n"
# Console 12-02: w3 PLAYED past the intro (SET_CONFIGURATION was the hang); the DS4 went solid blue, not red / green.
#   z5: w3 with the port handed to the DS4 once it runs (the full candidate; the red / green markers stay)
if _bisect in ("w3", "z5") or _prod:
    EDITS["modules/pademu/ds34usb.c"].append(
        (_setcfg, "    // OPL for Prism: no SET_CONFIGURATION. The PS3 configures a USB pad before it passes it to the PS2 side,\n"
                  "    // and this request from the PS2 side hung the game on the E01 (12-02 bisect z4 / w3)\n"
                  "    usb_config_set(0, 0, (void *)pad);\n"))
# Console 12-02 16:3x: p2 (= z5 without the LED markers) FROZE where z5 played. The only code difference is z5's LED
# writes (red at configure, green at the first report). Either z5 was lucky or that write matters; one run each cannot
# tell. Suspected race: port 1 switches from the console's pad to the USB pad MID-GAME, maybe inside the game's pad set-up
# (config-mode sequence), whenever the driver happens to finish. The default build (p3) removes the switch:
#   - the USB pad driver starts when pademu starts (usbd is loaded before it), so a pad plugged in before the game
#     is running before the game's first pad poll (stock started it lazily, inside the first emulated transfer);
#   - each port's choice (USB pad or the console's own) is made at the game's first pad command and then kept, so a pad
#     plugged in or out mid-game never switches a port under the game.
if _prod and os.environ.get("PRISM_PADEMU_EARLY"):   # p3 (not the default): driver at start + port choice kept
    EDITS["modules/pademu/pademu.c"] += [
        ("    pademu_setup(pad_enable, pad_vibration);\n",
         "    pademu_setup(pad_enable, pad_vibration);\n"
         "    // OPL for Prism: start the USB pad driver now (usbd is loaded before pademu), so a pad plugged in before the\n"
         "    // game starts owns its port from the game's first pad poll\n"
         "    pad_inited = PAD_INIT(pad_enable, pad_options);\n"),
        ("static u8 prism_en[MAX_PORTS];\n",
         "static u8 prism_en[MAX_PORTS];\n"
         "static u8 prism_kept[MAX_PORTS]; // OPL for Prism: the port's choice is made (at the game's first pad command)\n"),
        ("        prism_en[i] = pad[i].enabled && pad_inited && (PAD_GET_STATUS(i) & PAD_STATE_RUNNING);\n",
         "        if (!prism_kept[i]) { // decided once, then kept: never switch a port under a running game\n"
         "            prism_en[i] = pad[i].enabled && pad_inited && (PAD_GET_STATUS(i) & PAD_STATE_RUNNING);\n"
         "            prism_kept[i] = 1;\n        }\n"),
    ]
# p4 (12-03, the default; PRISM_PADEMU_NOMIRROR=1 builds without it for an A/B). The PC sweep (lr/opl/pademu_g13/sweep/
# RESULT.md) found no hang inside the config exchanges (hypothesis A not reproduced) but two others: (1) a hand-over on the
# poll that starts a set-up request makes libpad end it FAILED (k = 67 padEnterPressMode, k = 115 padSetActAlign), a wait
# that never ends in a game that waits for COMPLETE; (2) every hand-over after the game's set-up leaves it with a digital pad.
# Both because PADEMU's emulated pad starts digital whatever the console's pad was: pad[] is written only by commands PADEMU
# itself answers. p4: while a port is NOT emulated, PADEMU's state for it follows the console's own pad (what the game sent
# it, and the mode id it answers with), and at the hand-over the USB pad's analog / lock state is set from that state, so
# PADEMU's first answer is the pad the game already had.
_mirror = _prod and not os.environ.get("PRISM_PADEMU_NOMIRROR")
_mirror_call = "    prism_mirror(td); // OPL for Prism (p4)\n" if _mirror else ""
if _mirror:
    EDITS["modules/pademu/pademu.c"] += [
        ("static u8 prism_en[MAX_PORTS];\n",
         "static u8 prism_en[MAX_PORTS];\n\n"
         "// OPL for Prism (p4, 12-03): while a port is NOT emulated, PADEMU's state for it follows the console's own pad on\n"
         "// that port (what the game set, and the mode id the pad answers with), so PADEMU's first answer at the hand-over is\n"
         "// the pad the game already had. Stock started every emulated pad digital; on the PC stand-in a hand-over on the poll\n"
         "// that starts a set-up request made libpad end it FAILED (pademu_g13/sweep/RESULT.md, k = 67 / 115).\n"
         "static u8 prism_on[MAX_PORTS]; // the port was emulated: pademu_cmd sets it, prism_mirror clears it\n\n"
         "static void prism_mirror_cmd(int port, const u8 *in, const u8 *out)\n{\n"
         "    pad_status_t *p = &pad[port];\n    u8 id = out[1];\n    int i;\n\n"
         "    if (out[2] != 0x5A) // no pad answered\n        return;\n"
         "    switch (in[1]) {\n"
         "        case 0x42: // a poll: its answer's id is the pad's mode\n"
         "            if (id == DIGITAL_MODE || id == ANALOG_MODE || id == ANALOGP_MODE) {\n"
         "                p->mode_id = id;\n                p->mode = id != DIGITAL_MODE;\n"
         "                p->mode_p = id == ANALOGP_MODE;\n                p->mode_cfg = 0;\n            }\n"
         "            break;\n"
         "        case 0x43: // enter / exit config mode\n            p->mode_cfg = in[3];\n            break;\n"
         "        case 0x44: // set mode and lock (as pademu_cmd)\n"
         "            if (id == CONFIG_MODE) {\n"
         "                p->mode = in[3];\n                p->mode_lock = in[4];\n"
         "                p->mode_id = in[3] ? (p->mode_p ? ANALOGP_MODE : ANALOG_MODE) : DIGITAL_MODE;\n            }\n"
         "            break;\n"
         "        case 0x4D: // set act align: which bytes of a poll carry the motors (as pademu_cmd)\n"
         "            if (id == CONFIG_MODE) {\n"
         "                for (i = 0; i < 6; i++) {\n"
         "                    if (in[3 + i] == 0x00)\n                        p->rrum = i + 3;\n"
         "                    if (in[3 + i] == 0x01)\n                        p->lrum = i + 3;\n                }\n            }\n"
         "            break;\n"
         "        case 0x4F: // set button info: pressure (as pademu_cmd)\n"
         "            if (id == CONFIG_MODE) {\n"
         "                p->mode_id = ANALOGP_MODE;\n                p->mode_p = 1;\n"
         "                for (i = 0; i < 4; i++)\n                    p->mask[i] = in[3 + i];\n            }\n"
         "            break;\n"
         "    }\n}\n\n"
         "// after a transfer: each port PADEMU covers but did not answer this time takes the console pad's command and answer\n"
         "static void prism_mirror(sio2_transfer_data_t *td)\n{\n"
         "    u32 port1 = td->regdata[0] & 0x03, port2 = td->regdata[1] & 0x03;\n    int c;\n\n"
         "    for (c = 0; c < 2; c++)\n        if (!prism_en[c])\n            prism_on[c] = 0;\n"
         "    if ((td->regdata[0] & 0xF0) != 0x40 || td->in[0] != 0x01 || mtap_inited)\n        return;\n"
         "    if (port2 == 1) { // two commands: port 0's, then port 1's (found as pademu() finds it)\n"
         "        for (c = 5; c < (int)td->in_size - 3; c++)\n"
         "            if (td->in[c] == 0x01 && (td->in[c + 1] & 0xF0) == 0x40 && td->in[c + 2] == 0x00 && (c == 5 || c == 9 || c == 21))\n"
         "                break;\n"
         "        if (c >= (int)td->in_size - 3)\n            return;\n"
         "        if (!prism_en[0] && pad[0].enabled)\n            prism_mirror_cmd(0, td->in, td->out);\n"
         "        if (!prism_en[1] && pad[1].enabled)\n            prism_mirror_cmd(1, &td->in[c], &td->out[c]);\n"
         "    } else if (port1 < 2 && !prism_en[port1] && pad[port1].enabled)\n"
         "        prism_mirror_cmd(port1, td->in, td->out);\n}\n"),
        ("    sio2proc(td);\n}\n\nvoid pademu_setup(u8 ports, u8 vib)\n{\n",
         "    sio2proc(td);\n" + _mirror_call + "}\n\nvoid pademu_setup(u8 ports, u8 vib)\n{\n"),
        ("    if (!(PAD_GET_STATUS(port) & PAD_STATE_RUNNING)) {\n        pad[port].lrum = 2;\n        pad[port].rrum = 2;\n"
         "        return;\n    }\n",
         "    if (!(PAD_GET_STATUS(port) & PAD_STATE_RUNNING)) {\n        pad[port].lrum = 2;\n        pad[port].rrum = 2;\n"
         "        return;\n    }\n"
         "    if (!prism_on[port]) { // OPL for Prism (p4): the hand-over: the USB pad's analog / lock follows the mirrored mode\n"
         "        prism_on[port] = 1;\n        PAD_SET_MODE(pad[port].mode, pad[port].mode_lock, port);\n    }\n"),
    ]
# p5 (12-04, a session; the default, PRISM_PADEMU_NODIAG=1 builds without): the freeze diagnostics. p4 froze 1 run in 3 on
# the console and the helper's log stopped AT the freeze (the helper runs only on disc reads), so nothing said where.
# PADEMU now keeps a record in IOP RAM behind "PRISMPD1" (20 words, order in lr/opl/prism_hs/hs_ring.py PD_NAMES): hook
# calls, the call in flight ("inside", 0 = none) and how far it got ("stage"), pad transfers, PADEMU's answers, dropped
# transfers, per port: emulated / handed over / config mode, the transfer number of the last hand-over, the last 4
# commands and answer ids, the mirrored mode, the USB pad's status, DS4 report callbacks and failures. The PS3 helper's
# watch build (lr_usbcen.c, LR_HS_ONLY) copies it into its log ring every 5 s, and prism_bd_ig's heartbeat
# (PRISM_BD_HEARTBEAT=1) keeps the helper running while a frozen game reads nothing. Writes to one static struct: no
# waits, no USB, nothing the game sees.
_pdiag = _mirror and not os.environ.get("PRISM_PADEMU_NODIAG")
if _pdiag:
    EDITS["modules/pademu/pademu.c"] += [
        ("static void prism_pads_live(void)\n{\n",
         "// OPL for Prism (p5, 12-04): the freeze diagnostics record (apply_prism.py \"p5\"); read by the PS3 helper\n"
         "struct prism_pd_s\n{\n"
         "    char magic[8];\n"
         "    u32 calls, inside, stage; // hook calls; the call in flight (0 = none); the last step it reached\n"
         "    u32 xfers, emu, drop;     // pad transfers; transfers PADEMU answered; transfers dropped (2nd command not found)\n"
         "    u32 flags;                // en0 en1 on0 on1 inited mtap (bits 0-5) | cfg0 << 8 | cfg1 << 16\n"
         "    u32 ho[2];                // the pad transfer number of each port's last hand-over\n"
         "    u8 sw[4];                 // hand-overs port 0, hand-backs port 0, the same for port 1\n"
         "    u32 mode[2];              // mode | lock << 8 | mode_id << 16 | mode_p << 24\n"
         "    u32 cmd[2], ans[2];       // the last 4 command bytes / answer ids per port, newest in the low byte\n"
         "    u32 cur;                  // the call in flight: regdata[0] | regdata[1] << 8 | in[1] << 16 | in_size << 24\n"
         "    u32 st;                   // PAD_GET_STATUS(0) | PAD_GET_STATUS(1) << 8 at the last pad transfer\n"
         "    u32 rx, rxerr;            // DS4 report callbacks; failed ones (count | last result code << 16)\n"
         "};\n"
         "struct prism_pd_s prism_pd __attribute__((used)) = {{'P', 'R', 'I', 'S', 'M', 'P', 'D', '1'}};\n"
         "volatile u32 prism_rx_n, prism_rx_err; // ds34usb.c counts them (the BT build has no ds34usb: they stay 0)\n"
         "static u8 prism_pd_prev[2];\n"
         "#define PD_STAGE(n) (prism_pd.stage = (n))\n\n"
         "static void prism_pd_in(sio2_transfer_data_t *td)\n{\n"
         "    prism_pd.calls++;\n    prism_pd.inside = prism_pd.calls;\n    prism_pd.stage = 0;\n"
         "    prism_pd.cur = (td->regdata[0] & 0xFF) | (td->regdata[1] & 0xFF) << 8 | (u32)td->in[1] << 16 | (u32)(td->in_size & 0xFF) << 24;\n}\n\n"
         "static void prism_pd_out(sio2_transfer_data_t *td)\n{\n"
         "    u32 p = td->regdata[0] & 0x03;\n    int i, c;\n\n"
         "    if ((td->regdata[0] & 0xF0) == 0x40 && td->in[0] == 0x01 && !mtap_inited) {\n"
         "        if (p < 2) {\n"
         "            prism_pd.cmd[p] = prism_pd.cmd[p] << 8 | td->in[1];\n"
         "            prism_pd.ans[p] = prism_pd.ans[p] << 8 | td->out[1];\n        }\n"
         "        if ((td->regdata[1] & 0x03) == 1) { // port 1's command in a two-command transfer, found as pademu() finds it\n"
         "            for (c = 5; c < (int)td->in_size - 3; c++)\n"
         "                if (td->in[c] == 0x01 && (td->in[c + 1] & 0xF0) == 0x40 && td->in[c + 2] == 0x00 && (c == 5 || c == 9 || c == 21))\n"
         "                    break;\n"
         "            if (c < (int)td->in_size - 3) {\n"
         "                prism_pd.cmd[1] = prism_pd.cmd[1] << 8 | td->in[c + 1];\n"
         "                prism_pd.ans[1] = prism_pd.ans[1] << 8 | td->out[c + 1];\n            }\n        }\n    }\n"
         "    for (i = 0; i < 2; i++)\n"
         "        prism_pd.mode[i] = pad[i].mode | pad[i].mode_lock << 8 | (u32)pad[i].mode_id << 16 | (u32)pad[i].mode_p << 24;\n"
         "    prism_pd.flags = (prism_en[0] ? 1u : 0u) | (prism_en[1] ? 2u : 0u) | (prism_on[0] ? 4u : 0u) | (prism_on[1] ? 8u : 0u) |\n"
         "                     (pad_inited ? 16u : 0u) | (mtap_inited ? 32u : 0u) | (u32)pad[0].mode_cfg << 8 | (u32)pad[1].mode_cfg << 16;\n"
         "    prism_pd.rx = prism_rx_n;\n    prism_pd.rxerr = prism_rx_err;\n    prism_pd.inside = 0;\n}\n\n"
         "// a pad transfer, right after prism_pads_live(): count it, note hand-overs / hand-backs\n"
         "static void prism_pd_xfer(void)\n{\n    int i;\n\n"
         "    prism_pd.xfers++;\n"
         "    for (i = 0; i < 2; i++) {\n"
         "        if (prism_en[i] && !prism_pd_prev[i]) {\n"
         "            prism_pd.ho[i] = prism_pd.xfers;\n            prism_pd.sw[2 * i]++;\n"
         "        } else if (!prism_en[i] && prism_pd_prev[i])\n            prism_pd.sw[2 * i + 1]++;\n"
         "        prism_pd_prev[i] = prism_en[i];\n    }\n"
         "    prism_pd.st = (PAD_GET_STATUS(0) & 0xFF) | (PAD_GET_STATUS(1) & 0xFF) << 8;\n}\n\n"
         "static void prism_pads_live(void)\n{\n"),
        ("void pademu_hookSio2man(sio2_transfer_data_t *td, Sio2McProc sio2proc)\n{\n",
         "static void prism_pd_body(sio2_transfer_data_t *td, Sio2McProc sio2proc);\n\n"
         "// OPL for Prism (p5): the record brackets every call (\"inside\" stays set if a call never returns)\n"
         "void pademu_hookSio2man(sio2_transfer_data_t *td, Sio2McProc sio2proc)\n{\n"
         "    prism_pd_in(td);\n    prism_pd_body(td, sio2proc);\n    prism_pd_out(td);\n}\n\n"
         "static void prism_pd_body(sio2_transfer_data_t *td, Sio2McProc sio2proc)\n{\n"),
        ("            prism_pads_live(); // OPL for Prism\n",
         "            PD_STAGE(1); // OPL for Prism (p5)\n"
         "            prism_pads_live(); // OPL for Prism\n"
         "            prism_pd_xfer(); // OPL for Prism (p5)\n"
         "            PD_STAGE(2);\n"),
        ("                            if (ctrl + 3 == td->in_size) {\n                                return;\n",
         "                            if (ctrl + 3 == td->in_size) {\n"
         "                                prism_pd.drop++; // OPL for Prism (p5)\n                                return;\n"),
        ("pademu() then overwrites that port's answer\n                        sio2proc(td);\n",
         "pademu() then overwrites that port's answer\n"
         "                        PD_STAGE(3); // OPL for Prism (p5): the real transfer first\n"
         "                        sio2proc(td);\n"
         "                        PD_STAGE(4);\n"),
        ("    sio2proc(td);\n" + _mirror_call + "}\n\nvoid pademu_setup(u8 ports, u8 vib)\n{\n",
         "    PD_STAGE(prism_pd.stage | 0x10); // OPL for Prism (p5): the last call (0x10 | the step before it)\n"
         "    sio2proc(td);\n" + _mirror_call + "}\n\nvoid pademu_setup(u8 ports, u8 vib)\n{\n"),
        ("    td->stat6c = 0x1100; //?\n",
         "    prism_pd.emu++; // OPL for Prism (p5)\n    td->stat6c = 0x1100; //?\n"),
        ("        prism_on[port] = 1;\n        PAD_SET_MODE(pad[port].mode, pad[port].mode_lock, port);\n",
         "        prism_on[port] = 1;\n        PD_STAGE(prism_pd.stage | 0x20); // OPL for Prism (p5): setting the USB pad's mode\n"
         "        PAD_SET_MODE(pad[port].mode, pad[port].mode_lock, port);\n"),
        ("            i = PAD_GET_DATA(&out[3], out_size - 3, port);",
         "            PD_STAGE(prism_pd.stage | 0x40); // OPL for Prism (p5): reading the USB pad\n"
         "            i = PAD_GET_DATA(&out[3], out_size - 3, port);"),
    ]
    EDITS["modules/pademu/ds34usb.c"] += [
        ("static volatile u8 prism_rx_busy[MAX_PADS], prism_tx_busy[MAX_PADS];\n",
         "static volatile u8 prism_rx_busy[MAX_PADS], prism_tx_busy[MAX_PADS];\n"
         "extern volatile u32 prism_rx_n, prism_rx_err; // OPL for Prism (p5, pademu.c): report callbacks; failed ones\n"),
        ("static void prism_rx_cb(int resultCode, int bytes, void *arg)\n{\n    int pad = (int)arg;\n\n",
         "static void prism_rx_cb(int resultCode, int bytes, void *arg)\n{\n    int pad = (int)arg;\n\n"
         "    if (resultCode == USB_RC_OK) // OPL for Prism (p5)\n        prism_rx_n++;\n"
         "    else\n        prism_rx_err = ((prism_rx_err + 1) & 0xFFFF) | ((u32)resultCode << 16);\n"),
    ]
# PRISM_PADEMU_STUBK=<k> (12-03, a PC STAND-IN build only; with it unset NOTHING below runs and the default build is byte for
# byte what it was). z5's hook logic (the default's), but the USB pad driver is a STUB: not RUNNING until the k-th pad command
# the hook sees (a transfer addressed 0x01, counted from 1), then RUNNING with a neutral digital pad. Tests hypothesis A of
# DESIGN.md "p2 vs z5": the hand-over landing inside the game's pad set-up exchange. k lives in a 16-byte cell inside the
# pademu IRX ({"PSRK", k, "STKK", flags}) that sweep/run_sweep.py patches in the carrier disc per run, so one build serves
# every k. flags: bit0 = calibration fault "config commands answered wrongly" (the pad claims it is not in config mode),
# bit1 = calibration fault "the hook blocks forever at the hand-over". Everything is logged with the IOP's printf:
# "PSTUB <idx> p<port1>/<port2> n<in_size> c<cmd> e<en0><en1> r<out1><out2>" per pad transfer, "PSTUB HANDOVER", "PSTUB hb".
_stubk = os.environ.get("PRISM_PADEMU_STUBK")
if _stubk is not None:
    if not _prod:
        raise SystemExit("PRISM_PADEMU_STUBK needs the default (z5) PADEMU build: no BISECT, no STOCK")
    if os.environ.get("PRISM_PADEMU_EARLY"):
        raise SystemExit("PRISM_PADEMU_STUBK is z5's hook logic: not with PRISM_PADEMU_EARLY")
    _k = int(_stubk)
    EDITS["modules/pademu/imports.lst"] = [
        ("thbase_IMPORTS_start\nI_DelayThread\n", "thbase_IMPORTS_start\nI_DelayThread\nI_CreateThread\nI_StartThread\n"),
        ("sysclib_IMPORTS_start\n", "stdio_IMPORTS_start\nI_printf\nstdio_IMPORTS_end\n\nsysclib_IMPORTS_start\n"),
    ]
    EDITS["modules/pademu/pademu.c"] += [
        ("static u8 mtap_port = 0;\n",
         "static u8 mtap_port = 0;\n\n"
         "// OPL for Prism STUBK (PC stand-in only): the USB pad is a stub, RUNNING from the k-th pad command on\n"
         "static volatile u32 prism_stubk_cell[4] = {0x4B525350u, %du, 0x4B4B5453u, 0u}; // \"PSRK\", k, \"STKK\", flags\n"
         "static u32 prism_stub_idx, prism_stub_cur, prism_stub_handed;\n"
         "static int prism_stub_init(u8 pads, u8 options) { (void)pads; (void)options; return 1; }\n"
         "static int prism_stub_status(int port) { (void)port; return prism_stub_idx >= prism_stubk_cell[1] ? PAD_STATE_RUNNING : 0; }\n"
         # 12-03 p4 sweep: the stub's analog flag works as ds34usb's analog_btn does (set_mode: lock 3 -> 3, else mode;
         # get_data returns bit 0; 0 at connect). Before p4 nothing called set_mode outside an emulated 0x44, and the test
         # game locks its mode, so the 12-03 sweep's results do not depend on this
         "static u8 prism_stub_abtn;\n"
         "static int prism_stub_data(u8 *dst, int size, int port)\n{\n    u8 d[18];\n\n    (void)port;\n"
         "    if (size <= 0)\n        return prism_stub_abtn & 1;\n    mips_memset(d, 0, sizeof(d));\n    d[0] = 0xFF;\n    d[1] = 0xFF;\n"
         "    mips_memset(&d[2], 0x7F, 4);\n    mips_memcpy(dst, d, size < 18 ? size : 18);\n    return prism_stub_abtn & 1;\n}\n"
         "static void prism_stub_rumble(u8 l, u8 r, int port) { (void)l; (void)r; (void)port; }\n"
         "static int prism_stub_model(int port) { (void)port; return 3; }\n"
         "static void prism_stub_mode(int mode, int lock, int port) { (void)port; prism_stub_abtn = lock == 3 ? 3 : mode; }\n"
         "static void prism_stub_reset(void) { }\n"
         "static int prism_stub_hb(void *arg)\n{\n    u32 t = 0;\n\n    (void)arg;\n    for (;;) {\n        DelayThread(1000000);\n"
         "        printf(\"PSTUB hb %%u idx %%u\\n\", ++t, prism_stub_idx);\n    }\n    return 0;\n}\n"
         "#undef PAD_INIT\n#undef PAD_GET_STATUS\n#undef PAD_RESET\n#undef PAD_GET_DATA\n#undef PAD_GET_MODEL\n"
         "#undef PAD_SET_RUMBLE\n#undef PAD_SET_MODE\n"
         "#define PAD_INIT prism_stub_init\n#define PAD_GET_STATUS prism_stub_status\n#define PAD_RESET prism_stub_reset\n"
         "#define PAD_GET_DATA prism_stub_data\n#define PAD_GET_MODEL prism_stub_model\n#define PAD_SET_RUMBLE prism_stub_rumble\n"
         "#define PAD_SET_MODE prism_stub_mode\n" % _k),
        # a pad command: count it, remember it for the log line
        ("static void prism_pads_live(void)\n{\n    int i;\n\n",
         "static void prism_pads_live(void)\n{\n    int i;\n\n    prism_stub_cur = ++prism_stub_idx; // OPL for Prism STUBK\n"),
        ("        prism_en[i] = pad[i].enabled && pad_inited && (PAD_GET_STATUS(i) & PAD_STATE_RUNNING);\n}\n\n",
         "        prism_en[i] = pad[i].enabled && pad_inited && (PAD_GET_STATUS(i) & PAD_STATE_RUNNING);\n"
         "    if (prism_en[0] && !prism_stub_handed) { // OPL for Prism STUBK\n"
         "        prism_stub_handed = 1;\n"
         "        printf(\"PSTUB HANDOVER at idx %u mode %u lock %u id %02x p %u cfg %u\\n\", prism_stub_idx, pad[0].mode,\n"
         "               pad[0].mode_lock, pad[0].mode_id, pad[0].mode_p, pad[0].mode_cfg);\n"
         "        if (prism_stubk_cell[3] & 2) // calibration fault: the hook never returns\n"
         "            for (;;)\n                DelayThread(1000000);\n    }\n}\n\n"),
        # the log line: after the transfer, with the reply's id byte and the 0x5A
        ("    sio2proc(td);\n" + _mirror_call + "}\n\nvoid pademu_setup(u8 ports, u8 vib)\n{\n",
         "    if (prism_stub_cur) { // OPL for Prism STUBK\n"
         "        u32 cur = prism_stub_cur;\n        u32 c1 = td->in[1], e0 = prism_en[0], e1 = prism_en[1];\n\n"
         "        prism_stub_cur = 0;\n        sio2proc(td);\n" + _mirror_call.replace("    ", "        ", 1) +
         "        printf(\"PSTUB %u p%u/%u n%u c%02x e%u%u r%02x%02x\\n\", cur, port1, port2, td->in_size, c1, e0, e1, td->out[1], td->out[2]);\n"
         "        return;\n    }\n"
         "    sio2proc(td);\n" + _mirror_call + "}\n\nvoid pademu_setup(u8 ports, u8 vib)\n{\n"),
        # calibration fault 1: config-mode commands answered as if the pad were not in config mode
        ("    pademu_cmd(port, in, out, cmd_size);\n}\n",
         "    pademu_cmd(port, in, out, cmd_size);\n"
         "    if ((prism_stubk_cell[3] & 1) && in[1] >= 0x44 && in[1] <= 0x4F) // OPL for Prism STUBK: calibration fault\n"
         "        out[1] = 0x41;\n}\n"),
        ("    pademu_setup(pad_enable, pad_vibration);\n\n    return MODULE_RESIDENT_END;\n",
         "    pademu_setup(pad_enable, pad_vibration);\n\n"
         "    { // OPL for Prism STUBK: a heartbeat thread, and the start line\n"
         "        iop_thread_t th;\n        int tid;\n\n"
         "        th.attr = TH_C;\n        th.option = 0;\n        th.thread = (void *)prism_stub_hb;\n"
         "        th.stacksize = 0x800;\n        th.priority = 0x28;\n"
         "        tid = CreateThread(&th);\n        if (tid > 0)\n            StartThread(tid, 0);\n"
         "        printf(\"PSTUB start k=%u flags=%u ports=%02x thread %d\\n\", prism_stubk_cell[1], prism_stubk_cell[3], pad_enable, tid);\n"
         "    }\n\n    return MODULE_RESIDENT_END;\n"),
    ]
# p6 (12-04 16:4x, a session; the default, PRISM_PADEMU_NOREPORTGATE=1 builds without; not in STUBK stand-in builds, whose
# stub pad has no reports): a port is handed to the USB pad only once that pad has delivered a REPORT, not merely RUNNING.
# MEASURED on the E01 (run pd8_bully_froze_1p5s_into_intro_twice, PADEMU's record): the hand-over came at pad transfer 41,
# on the game's 0x43 (enter config) command, with rx 0 (the DS4 had sent no report although configured, light blue);
# PADEMU answered that one transfer and the game never polled the pads again. The runs that played had green (reports).
if _pdiag and not _stubk and not os.environ.get("PRISM_PADEMU_EARLY") and not os.environ.get("PRISM_PADEMU_NOREPORTGATE"):
    EDITS["modules/pademu/pademu.c"] += [
        ("volatile u32 prism_rx_n, prism_rx_err; // ds34usb.c counts them (the BT build has no ds34usb: they stay 0)\n",
         "volatile u32 prism_rx_n, prism_rx_err; // ds34usb.c counts them (the BT build has no ds34usb: they stay 0)\n"
         "volatile u8 prism_rx_ok[MAX_PORTS]; // OPL for Prism (p6): ds34usb.c sets a pad's flag at its first good report\n"
         "#ifdef USB\n#define PRISM_PAD_REPORTED(i) (prism_rx_ok[i])\n#else\n#define PRISM_PAD_REPORTED(i) 1\n#endif\n"),
        ("        prism_en[i] = pad[i].enabled && pad_inited && (PAD_GET_STATUS(i) & PAD_STATE_RUNNING);\n",
         "        prism_en[i] = pad[i].enabled && pad_inited && (PAD_GET_STATUS(i) & PAD_STATE_RUNNING) &&\n"
         "                      PRISM_PAD_REPORTED(i); // OPL for Prism (p6): only once the USB pad has sent a report\n"),
    ]
    EDITS["modules/pademu/ds34usb.c"] += [
        ("extern volatile u32 prism_rx_n, prism_rx_err; // OPL for Prism (p5, pademu.c): report callbacks; failed ones\n",
         "extern volatile u32 prism_rx_n, prism_rx_err; // OPL for Prism (p5, pademu.c): report callbacks; failed ones\n"
         "extern volatile u8 prism_rx_ok[]; // OPL for Prism (p6, pademu.c): this pad has delivered a report\n"),
        ("    if (resultCode == USB_RC_OK) // OPL for Prism (p5)\n        prism_rx_n++;\n",
         "    if (resultCode == USB_RC_OK) { // OPL for Prism (p5, p6)\n        prism_rx_n++;\n"
         "        if (bytes > 0 && pad < MAX_PADS)\n            prism_rx_ok[pad] = 1;\n    }\n"),
        ("    ds34pad[pad].devId = devId;\n\n    ds34pad[pad].status = DS34USB_STATE_AUTHORIZED;\n",
         "    ds34pad[pad].devId = devId;\n    prism_rx_ok[pad] = 0; // OPL for Prism (p6): a new device, no report yet\n\n"
         "    ds34pad[pad].status = DS34USB_STATE_AUTHORIZED;\n"),
    ]
# p7 (12-04 21:3x, a session; diagnostic builds; PRISM_PADEMU_NOLIVE=1 builds without): the record's st / rx / rxerr were
# copied only in prism_pd_out(), i.e. at the game's pad calls, so after a freeze (the game stops calling) they froze too
# and "rx 0" said only "no report before the last pad call". The DS4 callbacks now write them as they happen, so a
# frozen run shows whether reports (or errors) still arrive. Trigger being chased (Bananafuzzbuddy, 12-04): PADEMU on + the DS4 by
# cable + Cross pressed in the intro's first second -> freeze; any one of the three missing -> no freeze (DS3 checked).
if _pdiag and not _stubk and not os.environ.get("PRISM_PADEMU_NOLIVE"):
    EDITS["modules/pademu/pademu.c"] += [
        ("volatile u32 prism_rx_n, prism_rx_err; // ds34usb.c counts them (the BT build has no ds34usb: they stay 0)\n",
         "volatile u32 prism_rx_n, prism_rx_err; // ds34usb.c counts them (the BT build has no ds34usb: they stay 0)\n"
         "u32 *const prism_pd_live = &prism_pd.st; // OPL for Prism (p7): st, rx, rxerr, written by ds34usb.c's callbacks\n"),
    ]
    EDITS["modules/pademu/ds34usb.c"] += [
        ("extern volatile u32 prism_rx_n, prism_rx_err; // OPL for Prism (p5, pademu.c): report callbacks; failed ones\n",
         "extern volatile u32 prism_rx_n, prism_rx_err; // OPL for Prism (p5, pademu.c): report callbacks; failed ones\n"
         "extern u32 *const prism_pd_live; // OPL for Prism (p7, pademu.c): the record's st, rx, rxerr\n"
         "#define PRISM_LIVE() (prism_pd_live[0] = (ds34pad[0].status & 0xFF) | (ds34pad[1].status & 0xFF) << 8, \\\n"
         "                      prism_pd_live[1] = prism_rx_n, prism_pd_live[2] = prism_rx_err)\n"),
        ("        prism_rx_err = ((prism_rx_err + 1) & 0xFFFF) | ((u32)resultCode << 16);\n",
         "        prism_rx_err = ((prism_rx_err + 1) & 0xFFFF) | ((u32)resultCode << 16);\n"
         "    PRISM_LIVE(); // OPL for Prism (p7)\n"),
        ("    ds34pad[pad].status |= DS34USB_STATE_RUNNING;\n",
         "    ds34pad[pad].status |= DS34USB_STATE_RUNNING;\n    PRISM_LIVE(); // OPL for Prism (p7)\n"),
    ]
# p5 + STUBK (12-04, PC stand-in only): the stub's 1 s thread also prints PADEMU's freeze record, so a PCSX2 run shows it
# filling (on the console only the PS3 helper reads it)
if _stubk and _pdiag:
    EDITS["modules/pademu/pademu.c"] += [
        ("static int prism_stub_hb(void *arg)\n", "void prism_pd_print(void);\n\nstatic int prism_stub_hb(void *arg)\n"),
        ("        printf(\"PSTUB hb %u idx %u\\n\", ++t, prism_stub_idx);\n",
         "        printf(\"PSTUB hb %u idx %u\\n\", ++t, prism_stub_idx);\n        prism_pd_print();\n"),
        ("static void prism_pd_xfer(void)\n",
         "void prism_pd_print(void)\n{\n"
         "    printf(\"PSTUB pd calls %u inside %u stage %x xfers %u emu %u drop %u flags %x ho %u/%u sw %02x%02x%02x%02x m0 %08x \"\n"
         "           \"m1 %08x c0 %08x a0 %08x c1 %08x a1 %08x cur %08x st %x rx %u err %x\\n\", prism_pd.calls, prism_pd.inside,\n"
         "           prism_pd.stage, prism_pd.xfers, prism_pd.emu, prism_pd.drop, prism_pd.flags, prism_pd.ho[0], prism_pd.ho[1],\n"
         "           prism_pd.sw[3], prism_pd.sw[2], prism_pd.sw[1], prism_pd.sw[0], prism_pd.mode[0], prism_pd.mode[1],\n"
         "           prism_pd.cmd[0], prism_pd.ans[0], prism_pd.cmd[1], prism_pd.ans[1], prism_pd.cur, prism_pd.st, prism_pd.rx,\n"
         "           prism_pd.rxerr);\n}\n\n"
         "static void prism_pd_xfer(void)\n"),
    ]
if _bisect == "w2":
    EDITS["modules/pademu/ds34usb.c"].append(
        (_setcfg, "    // OPL for Prism BISECT w2: endpoints open, no SET_CONFIGURATION, never configured\n"))
if _bisect == "y1":
    EDITS["modules/pademu/pademu.c"].append(
        ("        if (!install_sio2hook())\n            return MODULE_NO_RESIDENT_END;\n",
         "        // OPL for Prism BISECT y1: resident, no sio2 hook installed\n"))
if _bisect == "y2":
    EDITS["modules/pademu/pademu.c"].append(
        ("void pademu_hookSio2man(sio2_transfer_data_t *td, Sio2McProc sio2proc)\n{\n    register u32 ctrl, port1, port2;\n",
         "void pademu_hookSio2man(sio2_transfer_data_t *td, Sio2McProc sio2proc)\n{\n    register u32 ctrl, port1, port2;\n\n"
         "    if (td) { // OPL for Prism BISECT y2: every transfer passed straight to sio2man\n"
         "        sio2proc(td);\n        return;\n    }\n"))
if _bisect == "y3":
    EDITS["modules/pademu/pademu.c"] += [
        ("    if (!pad_inited) {\n        pad_inited = PAD_INIT(pad_enable, pad_options);\n    }\n",
         "    pad_inited = 1; // OPL for Prism BISECT y3: the pad driver (ds34usb) is never started\n"),
        ("    if (!(PAD_GET_STATUS(port) & PAD_STATE_RUNNING)) {\n",
         "    if (port >= 0) { // OPL for Prism BISECT y3: no pad driver, every emulated port reads as no controller\n"),
    ]
if _bisect in ("x1", "x2"):
    EDITS["ee_core/src/iopmgr.c"].append(
        ("        LoadOPLModule(OPL_MODULE_ID_PADEMU, 0, sizeof(args_for_pademu), args_for_pademu);\n",
         "        (void)args_for_pademu; // OPL for Prism BISECT x1/x2: pademu.irx NOT loaded\n"))
if _bisect == "x2":
    EDITS["ee_core/src/iopmgr.c"].append(
        ("    if (config->GameMode == BDM_USB_MODE PADEMU_ARG) {\n",
         "    if (config->GameMode == BDM_USB_MODE) { // OPL for Prism BISECT x2: no usbd for PADEMU\n"))
# prism_hs (12-03, a session; Bananafuzzbuddy: "where are we at on the mic working and getting all audio to the headset?"): a USB
# audio headset (a wireless dongle such as the Turtle Beach 10F5:21B1) shown to the game as its Logitech USB Headset
# (lr/opl/prism_hs, DESIGN.md "Headset module plan"). Per game: $PrismHeadset=1 in the game's cfg (else OPL's global
# game cfg). It needs OPL's usbd, so the game's own USBD.IRX is faked as for PADEMU; it loads after PADEMU, so PADEMU
# keeps the untouched usbd. PRISM_NO_HEADSET=1 builds without it.
_headset = _bisect == "" and not os.environ.get("PRISM_NO_HEADSET")
if _headset:
    for _name, _old, _new in (
        ("src/opl.c", "int gPadEmuSettings;\n",
         "int gPadEmuSettings;\nint gPrismHeadset; // OPL for Prism: $PrismHeadset (prism_hs)\n"),
        ("include/opl.h", "extern int gEnablePadEmu;\n",
         "extern int gEnablePadEmu;\nextern int gPrismHeadset; // OPL for Prism\n"),
        ("src/supportbase.c",
         "    if (gEnablePadEmu) {\n        settings->fakemodule_flags |= FAKE_MODULE_FLAG_USBD;\n    }\n#endif\n",
         "    if (gEnablePadEmu) {\n        settings->fakemodule_flags |= FAKE_MODULE_FLAG_USBD;\n    }\n#endif\n"
         "    // OPL for Prism: $PrismHeadset (this game's cfg, else the global game cfg): prism_hs shows a USB audio headset\n"
         "    // to the game as its Logitech headset; it needs OPL's usbd, so the game's own USBD.IRX is faked as for PADEMU\n"
         "    gPrismHeadset = 0;\n"
         "    if (!configGetInt(configSet, \"$PrismHeadset\", &gPrismHeadset))\n"
         "        configGetInt(configGame, \"$PrismHeadset\", &gPrismHeadset);\n"
         "    if (gPrismHeadset)\n        settings->fakemodule_flags |= FAKE_MODULE_FLAG_USBD;\n"),
        ("ee_core/include/coreconfig.h", "    int PadMacroSettings;\n",
         "    int PadMacroSettings;\n    int PrismHeadset; // OPL for Prism: load usbd + prism_hs\n"),
        ("ee_core/include/modules.h", "    OPL_MODULE_ID_PADEMU,\n",
         "    OPL_MODULE_ID_PADEMU,\n    OPL_MODULE_ID_PRISMHS, // OPL for Prism\n"),
        ("src/system.c", "#define PADEMU_ARG || gEnablePadEmu\n",
         "#define PADEMU_ARG || gEnablePadEmu || gPrismHeadset // OPL for Prism: prism_hs needs usbd\n"),
        ("src/system.c", "    config->PadEmuSettings = (unsigned int)(gPadEmuSettings >> 8);\n",
         "    config->PadEmuSettings = (unsigned int)(gPadEmuSettings >> 8);\n"
         "    config->PrismHeadset = gPrismHeadset; // OPL for Prism\n"),
        ("src/system.c", "            irxptr_tab[modcount++].ptr = (void *)&usb_pademu_irx;\n        }\n    }\n#endif\n",
         "            irxptr_tab[modcount++].ptr = (void *)&usb_pademu_irx;\n        }\n    }\n#endif\n"
         "    if (gPrismHeadset) { // OPL for Prism: prism_hs\n"
         "        irxptr_tab[modcount].info = size_prism_hs_irx | SET_OPL_MOD_ID(OPL_MODULE_ID_PRISMHS);\n"
         "        irxptr_tab[modcount++].ptr = (void *)&prism_hs_irx;\n    }\n"),
        ("ee_core/src/iopmgr.c", "#define PADEMU_ARG || config->EnablePadEmuOp\n",
         "#define PADEMU_ARG || config->EnablePadEmuOp || config->PrismHeadset // OPL for Prism: prism_hs needs usbd\n"),
        ("ee_core/src/iopmgr.c",
         "        LoadOPLModule(OPL_MODULE_ID_PADEMU, 0, sizeof(args_for_pademu), args_for_pademu);\n    }\n#endif\n",
         "        LoadOPLModule(OPL_MODULE_ID_PADEMU, 0, sizeof(args_for_pademu), args_for_pademu);\n    }\n#endif\n"
         "    // OPL for Prism: prism_hs after usbd and PADEMU (they keep the untouched usbd), before the game's own drivers\n"
         "    if (iop_reboot_count >= 2 && config->PrismHeadset)\n"
         "        LoadOPLModule(OPL_MODULE_ID_PRISMHS, 0, 0, NULL);\n"),
        ("include/extern_irx.h", "IMPORT_BIN2C(prism_bd_ig_irx);\n",
         "IMPORT_BIN2C(prism_bd_ig_irx);\nIMPORT_BIN2C(prism_hs_irx);\n"),
        ("Makefile", "prism_bd.o prism_bd_ig.o \\\n", "prism_bd.o prism_bd_ig.o prism_hs.o \\\n"),
        ("Makefile", "$(EE_ASM_DIR)prism_bd_ig.c: modules/prism_bd_ig/prism_bd_ig.irx | $(EE_ASM_DIR)\n\t$(BIN2C) $< $@ $(*F)_irx\n",
         "$(EE_ASM_DIR)prism_bd_ig.c: modules/prism_bd_ig/prism_bd_ig.irx | $(EE_ASM_DIR)\n\t$(BIN2C) $< $@ $(*F)_irx\n\n"
         "modules/prism_hs/prism_hs.irx: modules/prism_hs\n\t$(MAKE) -C $<\n\n"
         "$(EE_ASM_DIR)prism_hs.c: modules/prism_hs/prism_hs.irx | $(EE_ASM_DIR)\n\t$(BIN2C) $< $@ $(*F)_irx\n"),
    ):
        EDITS.setdefault(_name, []).append((_old, _new))
# PRISM_NO_SPLIT_TRIM=1 (a PC calibration build only, 12-01): split images listed and joined, but each part NOT cut to
# its own size, i.e. the fragments as ps2sdk gives them. A part that is not a whole number of clusters must then fail.
if os.environ.get("PRISM_NO_SPLIT_TRIM"):
    EDITS = {k: [e for e in v if "this part's fragments end where its bytes do" not in e[1]] for k, v in EDITS.items()}
    EDITS["src/bdmsupport.c"].append(("    u64 prismPartBytes[16]; // OPL for Prism: each part's size, for a split set's layer 1\n",
                                      "    u64 prismPartBytes[16] = {0}; // calibration build: no trim, so nothing records the sizes\n"))
for name, lst in EDITS.items():
    p = os.path.join(tree, name)
    s = open(p, encoding="utf-8", newline="").read()
    for old, rep in lst:
        c = s.count(old)
        if c != 1:
            raise SystemExit("%s: pattern found %d times: %r" % (name, c, old[:70]))
        s = s.replace(old, rep)
    new[name] = s
for name, s in new.items():
    open(os.path.join(tree, name), "w", encoding="utf-8", newline="").write(s)

for mod in ("prism_bd", "prism_bd_ig") + (("prism_hs",) if _headset else ()):
    dst = os.path.join(tree, "modules", mod)
    if os.path.exists(dst):
        shutil.rmtree(dst)
    shutil.copytree(os.path.join(lrdir, mod), dst, ignore=shutil.ignore_patterns("cmp_pico", "pcsx2", "*.o", "*.irx", "t", "ths*"))
# the in-game build is the same source, compiled with -DPRISM_BD_INGAME (and its streams, prism_stream.h)
for f in ("prism_bd.c", "prism_stream.h"):
    shutil.copy(os.path.join(lrdir, "prism_bd", f), os.path.join(tree, "modules", "prism_bd_ig", f))
print("OPL for Prism: %d files patched, modules/prism_bd and prism_bd_ig copied" % len(new))
