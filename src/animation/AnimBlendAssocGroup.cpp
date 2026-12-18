#include "common.h"

#if defined _WIN32 && !defined __MINGW32__
#if defined __MWERKS__
#include <wctype.h>
#else
#include "ctype.h"
#endif
#else
#include <cwctype>
#endif

#include "General.h"
#include "RwHelper.h"
#include "ModelIndices.h"
#include "ModelInfo.h"
#include "AnimManager.h"
#include "RpAnimBlend.h"
#include "AnimBlendAssociation.h"
#include "AnimBlendAssocGroup.h"

CAnimBlendAssocGroup::CAnimBlendAssocGroup(void)
{
	animBlock = nil;
	assocList = nil;
	numAssociations = 0;
	firstAnimId = 0;
	groupId = -1;
}

CAnimBlendAssocGroup::~CAnimBlendAssocGroup(void)
{
	DestroyAssociations();
}

void
CAnimBlendAssocGroup::DestroyAssociations(void)
{
	if(assocList){
		delete[] assocList;
		assocList = nil;
		numAssociations = 0;
	}
}

CAnimBlendAssociation*
CAnimBlendAssocGroup::GetAnimation(uint32 id)
{
	if(!assocList || id - firstAnimId >= (uint32)numAssociations)
		return nil;
	return &assocList[id - firstAnimId];
}

CAnimBlendAssociation*
CAnimBlendAssocGroup::GetAnimation(const char *name)
{
	int i;
	for(i = 0; i < numAssociations; i++)
		if(assocList[i].hierarchy && !CGeneral::faststricmp(assocList[i].hierarchy->name, name))
			return &assocList[i];
	debug("\n\nCan't find the fucking animation %s\n\n\n", name);
	return nil;
}


CAnimBlendAssociation*
CAnimBlendAssocGroup::CopyAnimation(uint32 id)
{
	CAnimBlendAssociation *anim = GetAnimation(id);
	if(anim == nil)
		return nil;
	CAnimManager::UncompressAnimation(anim->hierarchy);
	return new CAnimBlendAssociation(*anim);
}

CAnimBlendAssociation*
CAnimBlendAssocGroup::CopyAnimation(const char *name)
{
	CAnimBlendAssociation *anim = GetAnimation(name);
	if(anim == nil)
		return nil;
	CAnimManager::UncompressAnimation(anim->hierarchy);
	return new CAnimBlendAssociation(*anim);
}

bool
strcmpIgnoringDigits(const char *s1, const char *s2)
{
	char c1, c2;

	for(;;){
		c1 = *s1;
		c2 = *s2;
		if(c1) s1++;
		if(c2) s2++;
		if(c1 == '\0' && c2 == '\0') return true;
#ifndef ASCII_STRCMP
		if(isdigit(c1) && isdigit(c2))
#else
		if(__ascii_isdigit(c1) && __ascii_isdigit(c2))
#endif
			continue;
#ifndef ASCII_STRCMP
		c1 = toupper(c1);
		c2 = toupper(c2);
#else
		c1 = __ascii_toupper(c1);
		c2 = __ascii_toupper(c2);
#endif

		if(c1 && c2 && c1 != c2)
			return false;
	}
}

CBaseModelInfo*
GetModelFromName(const char *name)
{
	int i;
	CBaseModelInfo *mi;
	char playername[32];

	if(strncasecmp(name, "CSplay", 6) == 0 &&
	   strncasecmp(CModelInfo::GetModelInfo(MI_PLAYER)->GetModelName(), "ig", 2) == 0){
		strcpy(playername, CModelInfo::GetModelInfo(MI_PLAYER)->GetModelName());
		playername[0] = 'C';
		playername[1] = 'S';
		name = playername;
	}

	for(i = 0; i < MODELINFOSIZE; i++){
		mi = CModelInfo::GetModelInfo(i);
		if(mi && mi->GetRwObject() && RwObjectGetType(mi->GetRwObject()) == rpCLUMP &&
		   strcmpIgnoringDigits(mi->GetModelName(), name))
			return mi;
	}
	return nil;
}

void
CAnimBlendAssocGroup::CreateAssociations(const char *name)
{
	int i;
	CAnimBlock *animBlock;

	DestroyAssociations();

	animBlock = CAnimManager::GetAnimationBlock(name);
	assocList = new CAnimBlendAssociation[animBlock->numAnims];
	numAssociations = 0;

	for(i = 0; i < animBlock->numAnims; i++){
		CAnimBlendHierarchy *anim = CAnimManager::GetAnimation(animBlock->firstIndex + i);
		CBaseModelInfo *model = GetModelFromName(anim->name);
		if(model){
			debug("Associated anim %s with model %s\n", anim->name, model->GetModelName());
			RpClump *clump = (RpClump*)model->CreateInstance();
			RpAnimBlendClumpInit(clump);
			assocList[i].Init(clump, anim);
			if(IsClumpSkinned(clump))
				RpClumpForAllAtomics(clump, AtomicRemoveAnimFromSkinCB, nil);
			RpClumpDestroy(clump);
			assocList[i].animId = firstAnimId + i;
			assocList[i].groupId = groupId;
		}else
			debug("\n\nCANNOT FIND MODELINFO WITH NAME %s\n\n\n", anim->name);
	}
	numAssociations = animBlock->numAnims;
}

// Approximate replacements for missing VC clips, only for the BR ped block.
// Each entry still gets its own association, flags and original animation ID.
static const char *PedClipAlias(const char *name)
{
	static const struct { const char *requested, *available; } aliases[] = {
		{"KO_shot_arml", "DAM_armL_frmFT"}, {"KO_shot_armR", "DAM_armR_frmFT"},
		{"KO_shot_legl", "DAM_LegL_frmFT"}, {"KO_shot_legR", "DAM_LegR_frmFT"},
		{"HIT_bodyblow", "DAM_stomach_frmFT"}, {"HIT_chest", "HitA_1"}, {"HIT_head", "HitA_3"},
		{"FIGHTsh_F", "FightShF"}, {"FIGHTsh_back", "FightShB"},
		{"FIGHTbodyblow", "FightA_1"}, {"FIGHThead", "FightA_2"},
		{"FIGHTkick", "FightA_3"}, {"FIGHTknee", "FightA_3"},
		{"FIGHTLhook", "FightA_2"}, {"FIGHTpunch", "FightA_1"},
		{"FIGHTrndhse", "FightA_3"}, {"FIGHTlngkck", "FightA_3"},
		{"FIGHTppunch", "FightA_M"}, {"FIGHTjab", "FightA_1"},
		{"FIGHTelbowL", "FightA_2"}, {"FIGHTelbowR", "FightA_2"},
		{"FIGHTbkickL", "FightA_3"}, {"FIGHTbkickR", "FightA_3"},
		{"punchR", "FightA_1"}, {"KICK_floor", "FightA_G"},
		{"WEAPON_throwu", "Shove_Partial"}, {"CAR_Qjack", "CAR_pullout_LHS"},
		{"DUCK_down", "DUCK_cower"}, {"DUCK_low", "WEAPON_crouch"},
		{"RBLOCK_Cshoot", "WEAPON_crouch"}, {"JOG_maleB", "JOG_femaleA"}
	};
	for(const auto &entry : aliases)
		if(!strcasecmp(name, entry.requested)) return entry.available;
	// Strafe groups use variants of walk_*, run_* and walkst_*.
	if(!strncasecmp(name, "walk", 4) || !strncasecmp(name, "run_", 4)){
		const char *direction = strrchr(name, '_');
		if(direction && !strcasecmp(direction, "_back")) return "GunMove_BWD";
		if(direction && !strcasecmp(direction, "_left")) return "GunMove_L";
		if(direction && !strcasecmp(direction, "_right")) return "GunMove_R";
	}
	return nil;
}

// Create associations from hierarchies for a given clump
void
CAnimBlendAssocGroup::CreateAssociations(const char *blockName, RpClump *clump, const char **animNames, int numAssocs)
{
	int i;

	DestroyAssociations();

	animBlock = CAnimManager::GetAnimationBlock(blockName);
	if(!animBlock || !clump) return;
	const bool brPed = animBlock->isANP3 && !strcasecmp(blockName, "ped");
	// In BR the rear doors have explicit side suffixes, in VC only the left does.
	static const char *const vanClips[] = {
		"van_open_back_lhs", "van_getin_back_lhs", "van_close_back_lhs", "van_getout_back_lhs",
		"van_open_back_rhs", "van_getin_back_rhs", "van_close_back_rhs", "van_getout_back_rhs"
	};
	int mapped = 0, fallback = 0;
	assocList = new CAnimBlendAssociation[numAssocs];

	numAssociations = 0;
	for(i = 0; i < numAssocs; i++){
		CAnimBlendHierarchy *hier = CAnimManager::GetAnimation(animNames[i], animBlock);
		if(!hier && animBlock->isANP3 && groupId == ASSOCGRP_VAN && i < (int)ARRAY_SIZE(vanClips)){
			hier = CAnimManager::GetAnimation(vanClips[i], animBlock);
			if(hier) ++mapped;
		}
		if(brPed && (!hier || hier->totalLength <= 0.0f)){
			const char *alias = PedClipAlias(animNames[i]);
			hier = alias ? CAnimManager::GetAnimation(alias, animBlock) : nil;
			if(hier && hier->totalLength > 0.0f)
				++mapped;
			else{
				hier = CAnimManager::GetAnimation("IDLE_stance", animBlock);
				++fallback;
			}
		}
		if(!hier || (animBlock->isANP3 && hier->totalLength <= 0.0f)){
			debug("Missing animation %s/%s\n", blockName, animNames[i]);
			DestroyAssociations();
			return;
		}
		assocList[i].Init(clump, hier);
		assocList[i].animId = firstAnimId + i;
		assocList[i].groupId = groupId;
	}
	numAssociations = numAssocs;
#ifdef ANDROID
	if(animBlock->isANP3 && (!brPed || groupId == ASSOCGRP_STD || mapped || fallback))
		__android_log_print(ANDROID_LOG_INFO, "BRANIM", "group=%s slots=%d exact=%d mapped=%d idleFallback=%d",
		                    CAnimManager::GetAnimGroupName((AssocGroupId)groupId), numAssocs, numAssocs-mapped-fallback, mapped, fallback);
#endif
}
