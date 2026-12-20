/* ROM 0x06010020  FUN_06010020  size=0x5A6 */
// @func 0x06010020 DECOMPILED
#include "ghidra_types.h"
#include "saturn_hw.h"
#include "kernel_syms.h"

void FUN_06010020(void)

{
  int *piVar1;
  int *piVar2;
  undefined4 *puVar3;
  undefined2 *puVar4;
  int *piVar5;
  undefined4 *puVar6;
  undefined1 *puVar7;
  undefined1 *puVar8;
  undefined *puVar9;
  undefined4 *puVar10;
  undefined4 *puVar11;
  code *pcVar12;
  undefined *puVar13;
  undefined *puVar14;
  undefined *puVar15;
  undefined *puVar16;
  undefined *puVar17;
  undefined *puVar18;
  undefined4 uVar19;
  undefined *puVar20;
  undefined *puVar21;
  int iVar22;
  uint uVar23;
  short sVar24;
  int extraout_r2;
  uint uVar25;
  undefined1 *puVar26;
  undefined1 uVar27;
  int iVar28;
  int iVar29;
  undefined4 uVar30;
  uint uVar31;
  
  piVar5 = (int *)DAT_06010184;
  puVar4 = (undefined2 *)DAT_06010178;
  puVar3 = (undefined4 *)DAT_06010170;
  piVar2 = (int *)DAT_0601016c;
  piVar1 = (int *)DAT_06010168;
  *DAT_06010168 = 2;
  *piVar2 = 0;
  *puVar3 = 0;
  *DAT_06010174 = 0;
  *puVar4 = 0;
  puVar4 = (undefined2 *)DAT_06010180;
  *DAT_0601017c = 0;
  *puVar4 = 1;
  *piVar5 = 0;
  *DAT_06010188 = 0;
  puVar6 = (undefined4 *)DAT_06010194;
  puVar3 = (undefined4 *)DAT_0601018c;
  *DAT_0601018c = (u32)PTR_s_THUNDER_FORCE_V_06019e83_1_06010190;
  puVar26 = (undefined1 *)DAT_0601019c;
  puVar7 = (undefined1 *)DAT_06010198;
  *puVar6 = (undefined4)DAT_06010198;
  puVar3[2] = (undefined4)puVar26;
  puVar8 = (undefined1 *)DAT_060101a0;
  *puVar7 = 0x30;
  puVar8[1] = 0;
  *puVar8 = 0;
  *puVar26 = 0;
  FUN_06010774();
  puVar3 = (undefined4 *)DAT_060101a8;
  *DAT_060101a4 = 1;
  *puVar3 = 0;
  puVar3 = (undefined4 *)DAT_060101ac;
  *DAT_060101ac = 0;
  puVar3[1] = 0;
  puVar3[2] = 0;
  puVar3[3] = 0;
  *(undefined2 *)(puVar3 + 4) = 0;
  *(undefined2 *)((int)puVar3 + 0x12) = 0;
  *(undefined2 *)(puVar3 + 5) = 0;
  *(undefined2 *)((int)puVar3 + 0x16) = 0;
  *(undefined2 *)(puVar3 + 6) = 3;
  *(undefined2 *)((int)puVar3 + 0x1a) = 3;
  *(undefined2 *)(puVar3 + 7) = 1;
  *(undefined2 *)((int)puVar3 + 0x1e) = 0;
  *(undefined2 *)(puVar3 + 0xd) = 0;
  *(undefined2 *)((int)puVar3 + 0x36) = 0;
  *(undefined2 *)(puVar3 + 8) = 0;
  *(undefined2 *)((int)puVar3 + 0x22) = 0;
  *(undefined2 *)(puVar3 + 9) = 0;
  iVar28 = (int)DAT_06010160;
  iVar22 = (int)DAT_0601015e;
  *(undefined1 *)((int)puVar3 + iVar22) = 7;
  puVar9 = PTR_FUN_060101b0;
  *(undefined1 *)((int)puVar3 + iVar22 + 1) = 7;
  (*(code *)puVar9)(iVar28 + (int)puVar3,0,8);
  (*(code *)PTR_FUN_060101b0)((int)puVar3 + DAT_06010160 + 0x18,0,8);
  uVar23 = DAT_060101b4;
  iVar22 = 0;
  uVar25 = (int)DAT_06010162 + DAT_060101b4;
  do {
    iVar28 = (int)(short)((short)iVar22 * 0x14);
    uVar31 = uVar23;
    do {
      *(undefined4 *)(uVar31 + iVar28) = 0;
      *(undefined4 *)(uVar31 + iVar28 + 4) = 0;
      *(undefined2 *)(uVar31 + iVar28 + 8) = 0;
      iVar29 = uVar31 + iVar28;
      *(undefined1 *)(uVar31 + iVar28 + 10) = 0;
      *(undefined1 *)(uVar31 + iVar28 + 0xb) = 0;
      *(undefined1 *)(iVar29 + 0x13) = 0;
      *(undefined1 *)(iVar29 + 0x12) = 0;
      *(undefined1 *)(iVar29 + 0x11) = 0;
      *(undefined1 *)(iVar29 + 0x10) = 0;
      *(undefined1 *)(iVar29 + 0xf) = 0;
      *(undefined1 *)(iVar29 + 0xe) = 0;
      *(undefined1 *)(iVar29 + 0xd) = 0;
      *(undefined1 *)(iVar29 + 0xc) = 0;
      uVar31 = uVar31 + (int)DAT_06010164;
    } while (uVar31 < uVar25);
    iVar22 = iVar22 + 1;
  } while (iVar22 < 0x14);
  iVar22 = 1;
  iVar28 = 0;
  do {
    *(short *)((int)puVar3 + iVar28 + 0x26) = (short)iVar22;
    iVar22 = iVar22 + 1;
    iVar28 = iVar28 + 2;
  } while (iVar22 < 8);
  FUN_060106ce();
  (*(code *)PTR_FUN_06010278)(DAT_060101bc,DAT_060101b8);
  iVar28 = (int)DAT_06010276;
  iVar22 = (*(code *)PTR_FUN_0601027c)(0);
  if (iVar22 == 2) {
    iVar22 = -1;
LAB_060101e8:
    *piVar5 = iVar22;
  }
  else {
    iVar22 = (*(code *)PTR_FUN_06010288)(PTR_s_T_FORCEV_00_06010284,DAT_06010280,iVar28);
    if (iVar22 == 0) {
      iVar22 = 2;
      goto LAB_060101e8;
    }
    iVar22 = (*(code *)PTR_FUN_0601028c)(iVar28);
    if (iVar22 == 0) {
      *piVar5 = 1;
    }
  }
  iVar22 = (*(code *)PTR_FUN_0601027c)(1);
  if (iVar22 == 2) {
    iVar22 = -1;
LAB_06010218:
    *DAT_06010290 = iVar22;
  }
  else {
    iVar22 = (*(code *)PTR_FUN_06010288)(PTR_s_T_FORCEV_00_06010284,DAT_06010280,iVar28);
    if (iVar22 == 0) {
      iVar22 = 2;
      goto LAB_06010218;
    }
    iVar22 = (*(code *)PTR_FUN_0601028c)(iVar28);
    if (iVar22 == 0) {
      *DAT_06010290 = 1;
    }
  }
  puVar9 = PTR_FUN_0601027c;
  iVar22 = *piVar5;
  if ((iVar22 == -1) || (*DAT_06010290 == -1)) {
    *DAT_06010294 = 0xffffffff;
  }
  else {
    if (iVar22 == 2) {
      *DAT_06010294 = 1;
      (*(code *)puVar9)(0);
    }
    else {
      iVar28 = *DAT_06010290;
      if (iVar28 != 2) {
        if ((iVar22 == 1) && (iVar28 == 1)) {
          *DAT_06010364 = 0;
          *piVar1 = 6;
        }
        else if (iVar22 == 1) {
          *DAT_06010364 = 1;
          (*(code *)PTR_FUN_06010368)(0);
        }
        else if (iVar28 == 1) {
          *DAT_06010364 = 2;
          (*(code *)PTR_FUN_06010368)(1);
        }
        else {
          *DAT_06010364 = -2;
        }
        goto LAB_060102de;
      }
      *DAT_06010294 = 2;
      (*(code *)PTR_FUN_0601027c)(1);
    }
    FUN_060107be();
  }
LAB_060102de:
  if (*DAT_06010364 < 0) {
    *piVar1 = -2;
  }
  uVar23 = (*(code *)PTR_FUN_0601036c)();
  if (((int)DAT_06010360 & uVar23) == 0) {
    *(undefined2 *)(puVar3 + 9) = 0;
  }
  else {
    *(undefined2 *)(puVar3 + 9) = 1;
  }
  iVar22 = (*(code *)PTR_FUN_06010378)(DAT_06010374,PTR_s_DEBUG_06010370,5);
  if (iVar22 == 0) {
    *piVar1 = 0;
    *piVar2 = 0;
  }
  pcVar12 = (code *)DAT_0601038c;
  puVar11 = (undefined4 *)DAT_06010388;
  puVar7 = (undefined1 *)DAT_06010384;
  puVar10 = (undefined4 *)DAT_06010380;
  puVar6 = (undefined4 *)DAT_0601037c;
  puVar26 = (undefined1 *)(DAT_06010384 + 1);
LAB_0601033e:
  do {
    while( true ) {
      (*(code *)PTR_FUN_06010390)();
      (*(code *)PTR_FUN_06010398)(DAT_06010394,(int)DAT_06010362);
      if (*piVar2 != 0) {
        if (puVar3[2] == 0) {
          uVar30 = 3;
        }
        else {
          uVar30 = 6;
        }
        iVar22 = *DAT_06010554;
        sVar24 = (*(code *)PTR_FUN_06010558)(uVar30);
        *(short *)(extraout_r2 + 2) = sVar24 + 1;
      }
      if (*piVar1 == 0) {
        *DAT_0601055c = *DAT_0601055c | (ushort)PTR_DAT_06010560;
      }
      puVar21 = PTR_PTR_06010760;
      puVar20 = PTR_PTR_0601075c;
      uVar19 = DAT_06010754;
      puVar18 = PTR_PTR_0601074c;
      puVar17 = PTR_PTR_06010590;
      puVar16 = PTR_PTR_06010588;
      uVar30 = DAT_06010584;
      puVar15 = PTR_PTR_06010580;
      puVar14 = PTR_PTR_0601057c;
      puVar13 = PTR_PTR_06010574;
      puVar9 = PTR_PTR_06010568;
      iVar22 = *piVar1;
      if (iVar22 != -2) break;
      *puVar6 = *(undefined4 *)PTR_PTR_06010568;
      iVar22 = (*(code *)PTR_FUN_06010570)(*(undefined4 *)puVar9,pcVar12,*DAT_0601056c,0);
      if (iVar22 == -1) {
        *piVar1 = -1;
      }
      else {
LAB_0601063e:
        iVar22 = 2;
LAB_06010640:
        *piVar1 = iVar22;
      }
    }
    if (iVar22 == -1) {
LAB_060106bc:
      *puVar6 = (undefined4)PTR_DAT_06010764;
      (*(code *)*DAT_06010768)();
      goto LAB_0601033e;
    }
    if (iVar22 == 0) {
      *DAT_06010564 = 0;
      FUN_060106ce();
      (*pcVar12)(0);
      goto LAB_0601033e;
    }
    if (iVar22 != 1) {
      if (iVar22 == 2) {
        *puVar6 = *(undefined4 *)PTR_PTR_0601057c;
        uVar30 = DAT_06010584;
        *puVar10 = *(undefined4 *)puVar15;
        iVar22 = (*(code *)PTR_FUN_06010570)(*(undefined4 *)puVar14,pcVar12,2,uVar30);
        if (iVar22 == -1) {
LAB_060104c8:
          *piVar1 = -1;
        }
        else {
          if (iVar22 == 0) {
            *piVar1 = 3;
            uVar27 = 0x30;
          }
          else {
            if (iVar22 != 1) goto LAB_060104c8;
            *piVar1 = 3;
            uVar27 = 0x31;
          }
LAB_06010650:
          *puVar7 = uVar27;
        }
        goto LAB_0601033e;
      }
      if (iVar22 != 3) {
        if (iVar22 == 4) {
          *puVar6 = *(undefined4 *)PTR_PTR_0601074c;
          *puVar10 = (undefined4)DAT_06010750;
          *puVar11 = (undefined4)puVar26;
          iVar22 = (*(code *)PTR_FUN_06010758)(*(undefined4 *)puVar18,pcVar12,3,uVar19);
          if (*DAT_06010748 == 0) {
            if (iVar22 != -1) {
              if (iVar22 == 0) goto LAB_0601063e;
              if (iVar22 == 1) {
                *piVar1 = 1;
                uVar27 = 0x30;
              }
              else {
                if (iVar22 != 2) goto LAB_06010654;
                *piVar1 = 3;
                uVar27 = 0x31;
              }
              goto LAB_06010650;
            }
LAB_06010654:
            if (*piVar2 == 0) {
              iVar22 = 3;
            }
            else {
              iVar22 = -1;
            }
            *piVar1 = iVar22;
            *puVar7 = 0x30;
          }
          else {
            *DAT_06010748 = 0;
            *piVar1 = 7;
            *puVar7 = 0;
          }
        }
        else if (iVar22 == 5) {
          *puVar6 = *(undefined4 *)PTR_PTR_0601075c;
          iVar22 = (*(code *)PTR_FUN_06010758)(*(undefined4 *)puVar20,pcVar12,0);
          piVar5 = (int *)DAT_06010748;
          if (iVar22 == -1) {
            *piVar1 = 3;
            uVar27 = 0x31;
          }
          else {
            *piVar1 = 4;
            *piVar5 = 1;
            uVar27 = 0x32;
          }
          *puVar7 = uVar27;
        }
        else if (iVar22 == 6) {
          *puVar6 = *(undefined4 *)PTR_PTR_06010574;
          iVar22 = (*(code *)PTR_FUN_06010570)(*(undefined4 *)puVar13,pcVar12,0);
          *piVar1 = 2;
          if (iVar22 == -1) {
LAB_06010484:
            *piVar1 = -1;
          }
          else {
            if (iVar22 == 0) {
              *DAT_0601056c = 1;
              uVar30 = 0;
            }
            else {
              if (iVar22 != 1) goto LAB_06010484;
              uVar30 = 1;
              *DAT_0601056c = 2;
            }
            (*(code *)PTR_FUN_06010578)(uVar30);
          }
        }
        else {
          if (iVar22 != 7) goto LAB_060106bc;
          *puVar6 = *(undefined4 *)PTR_PTR_06010760;
          *puVar10 = (undefined4)DAT_06010750;
          (*(code *)PTR_FUN_06010758)(*(undefined4 *)puVar21,pcVar12,2,uVar19);
          *piVar1 = 2;
        }
        goto LAB_0601033e;
      }
      *puVar6 = *(undefined4 *)PTR_PTR_06010588;
      *puVar10 = (undefined4)DAT_0601058c;
      *puVar11 = (undefined4)puVar26;
      iVar22 = (*(code *)PTR_FUN_06010570)(*(undefined4 *)puVar16,pcVar12,3,uVar30);
      if (iVar22 != -1) {
        if (iVar22 == 0) {
          *piVar2 = 1;
          *DAT_06010564 = 0;
          *piVar1 = 1;
          uVar27 = 0x31;
          goto LAB_06010650;
        }
        if ((iVar22 == 1) || (iVar22 == 2)) {
          *piVar2 = 0;
          FUN_060106ce(iVar22);
          *piVar1 = 1;
          *puVar7 = 0x30;
          goto LAB_0601033e;
        }
      }
      *piVar1 = -1;
      goto LAB_0601033e;
    }
    *puVar6 = *(undefined4 *)PTR_PTR_06010590;
    *puVar10 = (undefined4)DAT_0601058c;
    puVar9 = PTR_FUN_06010570;
    *DAT_06010594 = 0;
    iVar22 = (*(code *)puVar9)(*(undefined4 *)puVar17,pcVar12,2,uVar30);
    if (*piVar2 == 0) {
      iVar28 = 0;
    }
    else {
      iVar28 = *DAT_06010554 + 1;
    }
    *DAT_06010744 = iVar28;
    if (iVar22 != -1) {
      if (iVar22 == 0) {
        *piVar1 = 4;
        if (*piVar2 == 0) {
          uVar27 = 0x30;
          goto LAB_06010650;
        }
      }
      else {
        if (iVar22 == 1) {
          *DAT_06010748 = 1;
          iVar22 = 5;
          goto LAB_06010640;
        }
        if (iVar22 != 2) {
          if (iVar22 != 3) goto LAB_060105de;
          *piVar1 = 7;
          *puVar7 = 1;
          goto LAB_0601033e;
        }
        *piVar1 = 3;
      }
      uVar27 = 0x31;
      goto LAB_06010650;
    }
LAB_060105de:
    if (*piVar2 == 0) {
      iVar22 = 3;
    }
    else {
      iVar22 = -1;
    }
    *piVar1 = iVar22;
    *puVar7 = 0x30;
  } while( true );
}
