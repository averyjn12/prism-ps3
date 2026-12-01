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
         "            for (d = 0; d < 8; d++) { // G12 (11-30): <name>.iso in the four folders, then <name>.bin (a raw CD)\n"
         "                snprintf(path, sizeof(path), \"mass%d:%s/%s%s\", i, dirs[d % 4], name, d < 4 ? \".iso\" : \".bin\");\n"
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
         "    snprintf(gAutoLaunchBDMGame->extension, sizeof(gAutoLaunchBDMGame->extension), d < 4 ? \".iso\" : \".bin\");\n"
         "    snprintf(gAutoLaunchBDMGame->startup, sizeof(gAutoLaunchBDMGame->startup), \"%s\", startup);\n"
         "    gAutoLaunchBDMGame->media = (d % 4 == 3 || d >= 4) ? SCECdPS2CD : SCECdPS2DVD; // a .bin is a CD\n"
         "    gAutoLaunchBDMGame->format = GAME_FORMAT_ISO;\n"
         "    gAutoLaunchBDMGame->parts = 1;\n"
         "    gAutoLaunchBDMGame->sizeMB = st.st_size >> 20;\n"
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

for mod in ("prism_bd", "prism_bd_ig"):
    dst = os.path.join(tree, "modules", mod)
    if os.path.exists(dst):
        shutil.rmtree(dst)
    shutil.copytree(os.path.join(lrdir, mod), dst)
# the in-game build is the same source, compiled with -DPRISM_BD_INGAME (and its streams, prism_stream.h)
for f in ("prism_bd.c", "prism_stream.h"):
    shutil.copy(os.path.join(lrdir, "prism_bd", f), os.path.join(tree, "modules", "prism_bd_ig", f))
print("OPL for Prism: %d files patched, modules/prism_bd and prism_bd_ig copied" % len(new))
