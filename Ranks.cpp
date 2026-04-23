

#include "General.h"
#include "DARanksPlugin.h"

#include "da.h"             
#include "da_settings.h"   
#include "engine_da.h"      
#include "da_translation.h"
#include "da_vehicle.h"
#include "da_log.h"

#include "SoldierGameObj.h"
#include "SoldierGameObjDef.h"
#include "VehicleGameObjDef.h"
#include "VehicleGameObj.h"
#include "BuildingGameObj.h"
#include "SimpleGameObj.h"

#include "cPlayer.h"
#include "engine_player.h"
#include "engine_game.h"

#include <stdio.h>
#include <direct.h>  
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <windows.h>
#include <wininet.h>

#pragma comment(lib, "wininet.lib")

static void Merge_Preset_Vector(DynamicVectorClass<DARankPresetStat> &Target,const DynamicVectorClass<DARankPresetStat> &Source)
{
    for (int i = 0; i < Source.Count(); i++)
    {
        bool Found = false;
        for (int j = 0; j < Target.Count(); j++)
        {
            if (Target[j].Preset == Source[i].Preset)
            {
                Target[j].Count += Source[i].Count;
                Found = true;
                break;
            }
        }
        if (!Found)
            Target.Add(DARankPresetStat(Source[i].Preset.Peek_Buffer(), Source[i].Count));
    }
}

DARanksPlugin *DARanksPlugin::Instance = NULL;
DARanksPlugin *DARanksPlugin_Instance  = NULL;
static DARanksPlugin _DARanks_Instance;

DARanksPlugin::DARanksPlugin()
{
    Instance             = this;
    DARanksPlugin_Instance = this;

    Register_Event(DAEvent::SETTINGSLOADED);
    Register_Event(DAEvent::LEVELLOADED);
    Register_Event(DAEvent::GAMEOVER);
    Register_Event(DAEvent::PLAYERJOIN);
    Register_Event(DAEvent::PLAYERLEAVE);
    Register_Event(DAEvent::CHARACTERPURCHASE);
    Register_Event(DAEvent::VEHICLEPURCHASE);
    Register_Chat_Command((DAECC)&DARanksPlugin::Mini_Stats_Chat_Command, "!mrank");
    Register_Chat_Command((DAECC)&DARanksPlugin::Main_Stats_Chat_Command, "!stats");
    Register_Chat_Command((DAECC)&DARanksPlugin::Top_Chat_Command, "!top");
    Register_Object_Event(DAObjectEvent::KILLDEALT,   DAObjectEvent::SOLDIER | DAObjectEvent::VEHICLE | DAObjectEvent::BUILDING | DAObjectEvent::C4, INT_MAX);
    Register_Object_Event(DAObjectEvent::DAMAGEDEALT, DAObjectEvent::SOLDIER | DAObjectEvent::VEHICLE | DAObjectEvent::BUILDING, INT_MAX);

    m_MVPWeightBuilding       = 5.0f;
    m_MVPWeightVehicle        =  0.00133f;
    m_MVPWeightScore          =  0.002f;
    m_MVPWeightKill           =  0.0005f;
    m_MVPWeightBuildingRepair =  0.003f;
    m_MVPWeightVehicleRepair  =  0.001f;
    m_MVPPenaltyDeath                =  0.0001f;
    m_MVPPenaltyVehicleLost          =  0.000133f;
    m_MVPWeightBuildingDamage        =  0.00667f; 
    m_MVPWeightBuildingDamageVehicle =  0.0004f; 
    m_RepairCapBuilding       = 10000.0f;
    m_RepairCapVehicle        = 10000.0f;
    m_MinGameTime             = 120;    
    m_EnableMinPlayers  = false;
    m_SetTag            = false;
    m_ShowRankOnJoin    = false;
    m_DebugRankPoints   = false;
    m_MinPlayers        = 4;
    m_LastDamageLogPurge = 0;

    m_DataPath = "data/ranks.dat";
    m_JsonPath = "data/ranks.json";
    m_GlobalRankPath = "data/globalrankpoints.json";
    m_IgnorePath = "data/rankignore.txt";

    Load_Ignore_List();
    Load_Stats();
    Load_Global_Rank_Points();

    if (m_Records.Count() == 0)
        Load_From_JSON();
}

DARanksPlugin::~DARanksPlugin()
{
    Remove_Zero_Point_Records();
    Save_Stats();
    Export_JSON();
    // NOTE: Do NOT call Merge_Monthly_Into_Global() here.
    // The destructor fires on every server restart/plugin reload.
    // Merging here would add monthly points into global on every unload,
    // doubling (or worse) global totals each restart.
    // The merge only happens intentionally via Reset_Monthly_Data().
    Save_Global_Rank_Points();

    for (int i = 0; i < m_Records.Count(); i++)
        delete m_Records[i];
    m_Records.Delete_All();

    Instance             = NULL;
    DARanksPlugin_Instance = NULL;
}

// =============================================================================
//  Settings
// =============================================================================
void DARanksPlugin::Settings_Loaded_Event()
{
    DASettingsManager::Add_Settings("StatsData.ini");
    m_MVPWeightBuilding       = DASettingsManager::Get_Float("DARanks","MVPWeightBuilding",       5.0f);
    m_MVPWeightVehicle        = DASettingsManager::Get_Float("DARanks","MVPWeightVehicle",         0.00133f);
    m_MVPWeightScore          = DASettingsManager::Get_Float("DARanks","MVPWeightScore",           0.002f);
    m_MVPWeightKill           = DASettingsManager::Get_Float("DARanks","MVPWeightKill",            0.0005f);
    m_MVPWeightBuildingRepair = DASettingsManager::Get_Float("DARanks","MVPWeightBuildingRepair",  0.003f);
    m_MVPWeightVehicleRepair  = DASettingsManager::Get_Float("DARanks","MVPWeightVehicleRepair",   0.001f);
    m_MVPPenaltyDeath                = DASettingsManager::Get_Float("DARanks","MVPPenaltyDeath",                0.0001f);
    m_MVPPenaltyVehicleLost          = DASettingsManager::Get_Float("DARanks","MVPPenaltyVehicleLost",          0.000133f);
    m_MVPWeightBuildingDamage        = DASettingsManager::Get_Float("DARanks","MVPWeightBuildingDamage",        0.00667f);
    m_MVPWeightBuildingDamageVehicle = DASettingsManager::Get_Float("DARanks","MVPWeightBuildingDamageVehicle", 0.0004f);
    m_RepairCapBuilding       = DASettingsManager::Get_Float("DARanks","RepairCapBuilding",      10000.0f);
    m_RepairCapVehicle        = DASettingsManager::Get_Float("DARanks","RepairCapVehicle",       10000.0f);
    m_MinGameTime             = DASettingsManager::Get_Int  ("DARanks","MinGameTime",              120);
    m_EnableMinPlayers		  = DASettingsManager::Get_Bool ("DARanks","EnableMinPlayers", false);
    m_SetTag				  = DASettingsManager::Get_Bool ("DARanks","SetTag", false);
    m_ShowRankOnJoin          = DASettingsManager::Get_Bool ("DARanks","ShowRankOnJoin", false);
    m_DebugRankPoints         = DASettingsManager::Get_Bool ("DARanks","DebugRankPoints", false);
    m_MinPlayers			  = DASettingsManager::Get_Int  ("DARanks","MinPlayers", 4);
    if (m_MinPlayers < 1)
        m_MinPlayers = 1;

    DASettingsManager::Get_String(m_DataPath, "DARanks","DataPath","data/ranks.dat");
    DASettingsManager::Get_String(m_JsonPath, "DARanks","JsonPath","data/ranks.json");
    DASettingsManager::Get_String(m_GlobalRankPath, "DARanks","GlobalRankPath","data/globalrankpoints.json");
    DASettingsManager::Get_String(m_IgnorePath, "DARanks","IgnorePath","data/rankignore.txt");
    Load_Ignore_List();
}

void DARanksPlugin::Level_Loaded_Event()
{
    if (!m_SetTag) return;

    for (SLNode<cPlayer> *Node = Get_Player_List()->Head(); Node; Node = Node->Next())
    {
        cPlayer *Player = Node->Data();
        if (Player && Player->Is_Active())
            Update_Player_Rank_Tag(Player);
    }
} 

class DARanksResetMonthConsoleFunctionClass : public ConsoleFunctionClass {
public:
    const char *Get_Name()  { return "resetranks"; }
    const char *Get_Help()  { return "Clears live monthly rank data and updates the local rankpoint database."; }
    void Activate(const char *) {
        if (!DARanksPlugin::Instance) {
           Console_Output("[Ranks] ERROR: DARanksPlugin is not initialized.\n");
            return;
        }
        DARanksPlugin::Instance->Reset_Monthly_Data();
    }
};
Register_Console_Function(DARanksResetMonthConsoleFunctionClass);

class DARanksDeleteRankConsoleFunctionClass : public ConsoleFunctionClass {
public:
    const char *Get_Name()  { return "deleterank"; }
    const char *Get_Help()  { return "DELETERANK <name> - Removes a player from monthly and global rank data."; }
    void Activate(const char *ArgumentsString) {
        if (!DARanksPlugin::Instance) {
            Console_Output("[Ranks] ERROR: DARanksPlugin is not initialized.\n");
            return;
        }
        DATokenParserClass Parser(ArgumentsString, ' ');
        const char *Name = Parser.Get_Remaining_String();
        if (!Name || !*Name) {
            Console_Output("[Ranks] Usage: deleterank <name>\n");
            return;
        }
        if (DARanksPlugin::Instance->Delete_Rank(Name))
            Console_Output("[Ranks] Deleted rank data for %s\n", Name);
        else
            Console_Output("[Ranks] No rank entry found for %s\n", Name);
    }
};
Register_Console_Function(DARanksDeleteRankConsoleFunctionClass);

class DARanksIgnoreRankConsoleFunctionClass : public ConsoleFunctionClass {
public:
    const char *Get_Name()  { return "rankignore"; }
    const char *Get_Help()  { return "RANKIGNORE <name> - Toggles a player in the ranking ignore list."; }
    void Activate(const char *ArgumentsString) {
        if (!DARanksPlugin::Instance) {
            Console_Output("[Ranks] ERROR: DARanksPlugin is not initialized.\n");
            return;
        }
        DATokenParserClass Parser(ArgumentsString, ' ');
        const char *Name = Parser.Get_Remaining_String();
        if (!Name || !*Name) {
            Console_Output("[Ranks] Usage: rankignore <name>\n");
            return;
        }
        if (DARanksPlugin::Instance->Ignore_Rank(Name))
            Console_Output("[Ranks] %s is now ignored and their rank data has been removed.\n", Name);
        else if (DARanksPlugin::Instance->Unignore_Rank(Name))
            Console_Output("[Ranks] %s has been removed from the ignore list.\n", Name);
        else
            Console_Output("[Ranks] No ignore entry found for %s\n", Name);
    }
};
Register_Console_Function(DARanksIgnoreRankConsoleFunctionClass);

class DARanksMergeRanksConsoleFunctionClass : public ConsoleFunctionClass {
public:
    const char *Get_Name()  { return "mergeranks"; }
    const char *Get_Help()  { return "MERGERANKS <target> <source1> <source2> ... - Merges multiple aliases into one rank record."; }
    void Activate(const char *ArgumentsString) {
        if (!DARanksPlugin::Instance) {
            Console_Output("[Ranks] ERROR: DARanksPlugin is not initialized.\n");
            return;
        }

        DATokenParserClass Parser(ArgumentsString, ' ');
        const char *Target = Parser.Get_String();
        if (!Target || !*Target) {
            Console_Output("[Ranks] Usage: mergeranks <target> <source1> <source2> ...\n");
            return;
        }

        DynamicVectorClass<StringClass> SourceNames;
        for (const char *Source = Parser.Get_String(); Source && *Source; Source = Parser.Get_String())
            SourceNames.Add(StringClass(Source));

        if (!SourceNames.Count()) {
            Console_Output("[Ranks] Usage: mergeranks <target> <source1> <source2> ...\n");
            return;
        }

        if (DARanksPlugin::Instance->Merge_Ranks(Target, SourceNames))
            Console_Output("[Ranks] Merged rank data into %s\n", Target);
        else
            Console_Output("[Ranks] No source rank data was merged into %s\n", Target);
    }
};
Register_Console_Function(DARanksMergeRanksConsoleFunctionClass);

// =============================================================================
//  Player join / leave
// =============================================================================
void DARanksPlugin::Player_Join_Event(cPlayer *Player)
{
    if (!Player) return;
    StringClass Name;
    Get_Name_From_Player(Player, Name);
    if (!Name.Get_Length()) return;
    if (Is_Ignored_Player(Name.Peek_Buffer())) return;
    Get_Or_Create_Session(Name.Peek_Buffer(), Player->Get_Player_Type());

    if (m_SetTag)
    {
        Update_Player_Rank_Tag(Player);
    }
    if (m_ShowRankOnJoin)
	{
        DARankRecord *MonthlyRecord = Find_Record(Name.Peek_Buffer());
        const DAGlobalRankRecord *GlobalRecord = Find_Global_Record(Name.Peek_Buffer());
        int MonthlyRank = MonthlyRecord ? Get_Record_Rank(MonthlyRecord) : 0;
        int GlobalRank = GlobalRecord ? Get_Global_Record_Rank(GlobalRecord) : 0;
        float MonthlyRankPoints = MonthlyRecord ? MonthlyRecord->TotalRankPoints : 0.0f;
        float GlobalRankPoints = GlobalRecord ? GlobalRecord->RankPoints : 0.0f;

		char PointsMsg[256];

		if (GlobalRank <= 0 && MonthlyRank <= 0)
		{
			_snprintf_s(PointsMsg, sizeof(PointsMsg), _TRUNCATE, "is unranked");
		}
		else if (GlobalRank > 0 && MonthlyRank > 0)
		{
			_snprintf_s(
				PointsMsg, sizeof(PointsMsg), _TRUNCATE,"is ranked %d overall with %.0f points and %d this month with %.0f points",GlobalRank, GlobalRankPoints, MonthlyRank, MonthlyRankPoints);
		}
		else if (GlobalRank > 0)
		{
			_snprintf_s(
				PointsMsg, sizeof(PointsMsg), _TRUNCATE,"is ranked %d overall with %.0f points",GlobalRank, GlobalRankPoints);
		}
		else
		{
			_snprintf_s(
				PointsMsg, sizeof(PointsMsg), _TRUNCATE,"is ranked %d this month with %.0f points",MonthlyRank, MonthlyRankPoints);
		}
		DA::Host_Message("%s %s", Name.Peek_Buffer(), PointsMsg);
	}
}

void DARanksPlugin::Player_Leave_Event(cPlayer *Player)
{
    if (!Player) return;

    StringClass Name;
    Get_Name_From_Player(Player, Name);
    if (!Name.Get_Length()) return;
    if (Is_Ignored_Player(Name.Peek_Buffer())) return;

    if (m_EnableMinPlayers && The_Game()->Get_Current_Players() < m_MinPlayers)
    {
        Remove_Session(Name);
        for (int i = 0; i < m_PaidCharPlayers.Count(); i++)
            if (m_PaidCharPlayers[i].Name == Name)
            {
                m_PaidCharPlayers.Delete(i);
                break;
        }
        return;
    }

    DARankSession *S = Find_Session(Name.Peek_Buffer());
    if (S)
    {
        S->Team = Player->Get_Player_Type();
        S->ScoreSaved = Player->Get_Score();
    }
    for (int i = 0; i < m_PaidCharPlayers.Count(); i++)
        if (m_PaidCharPlayers[i].Name == Name)
        {
            m_PaidCharPlayers.Delete(i);
            break;
        }
}

// =============================================================================
//  Game over
// =============================================================================
void DARanksPlugin::Game_Over_Event()
{
    if (!Should_Record_Stats())
    {
        m_Session.Delete_All();
        m_PaidCharPlayers.Delete_All();
        m_DamageLog.Delete_All();
        return;
    }

    // Find MVP - weighted: buildings x50, vehicles x10, score x0.5, kills x1
    StringClass MVPName  = "";
    float       MVPScore = 0.0f;
    for (int i = 0; i < m_Session.Count(); i++)
    {
        DARankSession &S = m_Session[i];
        float FinalScore = Get_Final_Session_Score(S);
        float MVP = (S.BuildingsDestroyed       * m_MVPWeightBuilding)
                  + (S.BuildingDamagePoints)
                  + (S.VehicleKillRankPoints    * m_MVPWeightVehicle)
                  + (FinalScore                 * m_MVPWeightScore)
                  + (S.KillRankPoints           * m_MVPWeightKill)
                  + (S.BuildingRepairPoints     * m_MVPWeightBuildingRepair)
                  + (S.VehicleRepairPoints      * m_MVPWeightVehicleRepair);
        if (MVP > MVPScore)
        {
            MVPScore = MVP;
            MVPName  = S.Name;
        }
    }

    for (int i = 0; i < m_Session.Count(); i++)
    {
        DARankSession &S = m_Session[i];
        float FinalScore = Get_Final_Session_Score(S);
        float RankPoints = Calculate_Rank_Points(S, FinalScore);

        // Only count the game if the player was present for the minimum time
        DWORD ElapsedSec = (GetTickCount() - S.JoinTick) / 1000;
        bool  TimeOK     = (m_MinGameTime <= 0 || (int)ElapsedSec >= m_MinGameTime);

        if (m_DebugRankPoints)
        {
            for (SLNode<cPlayer> *N = Get_Player_List()->Head(); N; N = N->Next())
            {
                cPlayer *P = N->Data();
                if (!P) continue;
                StringClass PName;
                Get_Name_From_Player(P, PName);
                if (PName == S.Name)
                {
                    Debug_Rank_Point_Message(P,
                        "%s rank point summary: total %.2f | score %.2f | infantry %.2f | vehicle %.2f | building %.2f | bld dmg %.2f | bld repair %.2f | veh repair %.2f | death pen -%.2f | veh lost pen -%.2f",
                        S.Name.Peek_Buffer(), RankPoints,
                        (FinalScore * m_MVPWeightScore),
                        (S.KillRankPoints * m_MVPWeightKill),
                        (S.VehicleKillRankPoints * m_MVPWeightVehicle),
                        (S.BuildingsDestroyed * m_MVPWeightBuilding),
                        S.BuildingDamagePoints,
                        (S.BuildingRepairPoints * m_MVPWeightBuildingRepair),
                        (S.VehicleRepairPoints * m_MVPWeightVehicleRepair),
                        (S.DeathCostPoints * m_MVPPenaltyDeath),
                        (S.VehicleLostCostPoints * m_MVPPenaltyVehicleLost));
                    break;
                }
            }
        }

        Commit_Session(S, FinalScore, RankPoints, TimeOK, (MVPName == S.Name && MVPScore > 0.0f));
    }

    m_Session.Delete_All();
    m_PaidCharPlayers.Delete_All();
    m_DamageLog.Delete_All();
    Save_Stats();
    Export_JSON();
}

// Returns the purchased cost for a paid character, or 0.0f if the player is on a free character
static float Get_Paid_Char_Cost(const DynamicVectorClass<DARankPaidChar> &List, const StringClass &Name)
{
    for (int i = 0; i < List.Count(); i++)
        if (List[i].Name == Name) return List[i].Cost;
    return 0.0f;
}

// =============================================================================
//  Kill_Event
// =============================================================================
void DARanksPlugin::Kill_Event(DamageableGameObj *Victim, ArmedGameObj *Killer,float, unsigned int, float, DADamageType::Type)
{
    if (!Victim) return;

    // ---- Resolve killer player ----
    StringClass KillerName;
    int         KillerTeam      = -1;
    cPlayer    *KillerPlayer    = NULL;

    if (Killer)
    {
        if (SoldierGameObj *KS = Killer->As_SoldierGameObj())
        {
            if (cPlayer *KP = KS->Get_Player())
            {
                Get_Name_From_Player(KP, KillerName);
                KillerTeam = KP->Get_Player_Type();
                KillerPlayer = KP;
            }
        }
        else if (VehicleGameObj *KV = Killer->As_VehicleGameObj())
        {
            SoldierGameObj *Driver = KV->Get_Driver();
            if (Driver)
            {
                if (cPlayer *KP = Driver->Get_Player())
                {
                    Get_Name_From_Player(KP, KillerName);
                    KillerTeam      = KP->Get_Player_Type();
                    KillerPlayer = KP;
                }
            }
        }
    }

    bool HaveKiller = (KillerName.Get_Length() > 0);

    // ---- Building ----
    if (BuildingGameObj *VB = Victim->As_BuildingGameObj())
    {
        if (HaveKiller && VB->Get_Player_Type() != KillerTeam)
        {
            const char *VP = Victim->Get_Definition().Get_Name();
            DARankSession *KS = Get_Or_Create_Session(KillerName.Peek_Buffer(), KillerTeam);
            if (KS)
            {
                Add_Preset_Stat(KS->BuildingsKilled, VP);
                Session_Note_Building_Kill(KillerName.Peek_Buffer());
                if (m_DebugRankPoints && KillerPlayer)
                    Debug_Rank_Point_Message(KillerPlayer,
                        "%s building destroyed (%s) — damage points already awarded in real time",
                        KillerName.Peek_Buffer(), VP);
            }
            // Building damage points were already awarded in real time via Damage_Event
        }
        return;
    }

    // ---- Vehicle ----
    if (VehicleGameObj *VV = Victim->As_VehicleGameObj())
    {
        const char *VP = Victim->Get_Definition().Get_Name();
        cPlayer *VehicleOwner = DAVehicleManager::Get_Vehicle_Owner(VV);
        int VictimVehicleTeam = DAVehicleManager::Get_Team(VV);
        if (VictimVehicleTeam == -2)
            VictimVehicleTeam = Victim->Get_Player_Type();
        if (VictimVehicleTeam == -2 && VehicleOwner && VehicleOwner->Is_Active())
            VictimVehicleTeam = VehicleOwner->Get_Player_Type();
        bool SameOwner = false;
        if (VehicleOwner && HaveKiller)
        {
            StringClass OwnerName;
            Get_Name_From_Player(VehicleOwner, OwnerName);
            SameOwner = (OwnerName == KillerName);
        }

        // Always clear the damage log for this vehicle when it dies, regardless of team,
        // so stale entries never bleed into a recycled NetworkID.
        const int VehicleNetID = VV->Get_Network_ID();

        if (HaveKiller && (VictimVehicleTeam == -2 || VictimVehicleTeam != KillerTeam) && !SameOwner)
        {
            DARankSession *KS = Get_Or_Create_Session(KillerName.Peek_Buffer(),
                                                      KillerTeam);
            if (KS)
            {
                Add_Preset_Stat(KS->VehiclesKilled, VP);
                Session_Note_Vehicle_Kill(KillerName.Peek_Buffer());
            }

            float VehCost = 0.0f;
            for (int i = 0; i < m_VehicleCosts.Count(); i++)
                if (m_VehicleCosts[i].Name == VP) { VehCost = m_VehicleCosts[i].Cost; break; }

            if (VehCost > 0.0f)
            {
                // Distribute proportionally; read teams BEFORE any Get_Or_Create_Session call
                // to avoid dangling pointers if m_Session reallocates.
                float TotalDamage = Get_Total_Damage(VehicleNetID);
                if (TotalDamage <= 0.0f)
                {
                    DARankSession *KS2 = Get_Or_Create_Session(KillerName.Peek_Buffer(), KillerTeam);
                    if (KS2) KS2->VehicleKillRankPoints += VehCost;
                }
                else
                {
                    for (int di = 0; di < m_DamageLog.Count(); di++)
                    {
                        if (m_DamageLog[di].NetworkID != VehicleNetID) continue;
                        // Snapshot contributor names and teams before any session creation
                        // that could reallocate m_Session and invalidate pointers.
                        struct ContribSnapshot { StringClass Name; int Team; float Share; };
                        DynamicVectorClass<ContribSnapshot> Snapshots;
                        for (int dj = 0; dj < m_DamageLog[di].Contributors.Count(); dj++)
                        {
                            const DARankDamageEntry &E = m_DamageLog[di].Contributors[dj];
                            DARankSession *S2 = Find_Session(E.Name.Peek_Buffer());
                            ContribSnapshot Snap;
                            Snap.Name  = E.Name;
                            Snap.Team  = S2 ? S2->Team : KillerTeam;
                            Snap.Share = E.Damage / TotalDamage;
                            Snapshots.Add(Snap);
                        }
                        // Now safe to call Get_Or_Create_Session without dangling-pointer risk
                        for (int dj = 0; dj < Snapshots.Count(); dj++)
                        {
                            ContribSnapshot &Snap = Snapshots[dj];
                            DARankSession *CS2 = Get_Or_Create_Session(Snap.Name.Peek_Buffer(), Snap.Team);
                            if (CS2)
                            {
                                CS2->VehicleKillRankPoints += VehCost * Snap.Share;
                                if (m_DebugRankPoints)
                                {
                                    for (SLNode<cPlayer> *N2 = Get_Player_List()->Head(); N2; N2 = N2->Next())
                                    {
                                        cPlayer *P2 = N2->Data();
                                        if (!P2) continue;
                                        StringClass PName2;
                                        Get_Name_From_Player(P2, PName2);
                                        if (PName2 == Snap.Name)
                                        {
                                            Debug_Rank_Point_Message(P2,
                                                "%s +%.2f rank points: vehicle destroyed share (%s, %.0f%%)",
                                                Snap.Name.Peek_Buffer(), VehCost * Snap.Share, VP, Snap.Share * 100.0f);
                                            break;
                                        }
                                    }
                                }
                            }
                        }
                        break;
                    }
                }
            }
        }
        // Always clear — prevents stale entries bleeding into a recycled NetworkID
        Clear_Damage_Log(VehicleNetID);

        // Death credit to all occupants (driver is index 0, passengers follow)
        for (int Seat = 0; Seat < VV->Get_Occupant_Count(); Seat++)
        {
            SoldierGameObj *Occ = VV->Get_Occupant(Seat);
            if (!Occ) continue;
            cPlayer *OccPlayer = Occ->Get_Player();
            if (!OccPlayer) continue;
            StringClass OccName;
            Get_Name_From_Player(OccPlayer, OccName);
            DARankSession *OccSess = Get_Or_Create_Session(
                OccName.Peek_Buffer(), OccPlayer->Get_Player_Type());
            if (!OccSess) continue;
            if (Seat == 0) // driver logs the vehicle lost and takes the vehicle penalty
            {
                Add_Preset_Stat(OccSess->VehiclesLost, Victim->Get_Definition().Get_Name());

                // Accumulate vehicle lost penalty — same bracket as vehicle kill points
                float VehCostForPenalty = 0.0f;
                for (int vi = 0; vi < m_VehicleCosts.Count(); vi++)
                    if (m_VehicleCosts[vi].Name == VP) { VehCostForPenalty = m_VehicleCosts[vi].Cost; break; }
                if (VehCostForPenalty > 0.0f)
                {
                    OccSess->VehicleLostCostPoints += VehCostForPenalty;
                    if (m_DebugRankPoints)
                        Debug_Rank_Point_Message(OccPlayer,
                            "%s -%.2f rank points: vehicle lost (%s, cost %.0f)",
                            OccName.Peek_Buffer(),
                            (VehCostForPenalty * m_MVPPenaltyVehicleLost), VP, VehCostForPenalty);
                }
            }
            OccSess->Deaths++;
        }
        return;
    }

    // ---- Infantry ----
    if (SoldierGameObj *VS = Victim->As_SoldierGameObj())
    {
        const char *VP = Victim->Get_Definition().Get_Name();

        // Skip friendly fire
        cPlayer *VictimPlayer = VS->Get_Player();
        if (HaveKiller && VictimPlayer && VictimPlayer->Get_Player_Type() == KillerTeam)
            return;

        // Only count as a kill/death if victim was on a paid character
        StringClass VictimName2;
        if (VictimPlayer)
            Get_Name_From_Player(VictimPlayer, VictimName2);
        float VictimCost = Get_Paid_Char_Cost(m_PaidCharPlayers, VictimName2);
        bool  VictimPaid = (VictimCost > 0.0f);

        if (HaveKiller)
        {
            DARankSession *KS = Get_Or_Create_Session(KillerName.Peek_Buffer(), KillerTeam);
            if (KS)
            {
                Add_Preset_Stat(KS->InfantryKilled, VP);
                if (VictimPaid)
                {
                    Session_Note_Kill(KillerName.Peek_Buffer());
                    // Distribute kill points proportionally based on damage dealt
                    int NetworkID = VS->Get_Network_ID();
                    Distribute_Kill_Points(NetworkID, VictimCost, KillerName.Peek_Buffer(), KillerTeam, "infantry kill", VP);
                    Clear_Damage_Log(NetworkID);
                }
            }
        }
        else if (VictimPaid)
        {
            // World kill — still clear the log
            Clear_Damage_Log(VS->Get_Network_ID());
        }

        // Skip death credit if victim died inside a vehicle - vehicle block handles it
        if (VS->Get_Vehicle() != NULL) return;

        // Character-loss preset stats count for any infantry death.
        // Paid-character death totals/penalties still only apply to paid characters.
        if (VictimPlayer)
        {
            DARankSession *VSess = Get_Or_Create_Session(
                VictimName2.Peek_Buffer(), VictimPlayer->Get_Player_Type());
            if (!VSess) return;
            Add_Preset_Stat(VSess->CharactersLost, VP);
            if (!VictimPaid) return;
            VSess->Deaths++;

            // Accumulate death penalty — raw cost based
            VSess->DeathCostPoints += VictimCost;
            if (m_DebugRankPoints)
                Debug_Rank_Point_Message(VictimPlayer,
                    "%s -%.2f rank points: death (%s, cost %.0f)",
                    VictimName2.Peek_Buffer(),
                    (VictimCost * m_MVPPenaltyDeath), VP, VictimCost);

            // Remove from paid list - they will respawn as free char
            for (int i = 0; i < m_PaidCharPlayers.Count(); i++)
                if (m_PaidCharPlayers[i].Name == VictimName2)
                    { m_PaidCharPlayers.Delete(i); break; }
        }
    }
}

// =============================================================================
//  Damage_Event - logs damage contributions and handles repairs
// =============================================================================
void DARanksPlugin::Damage_Event(DamageableGameObj *Victim, ArmedGameObj *Damager,float Damage, unsigned int, float, DADamageType::Type)
{
    if (!Victim || !Damager) return;

    // ---- Positive damage — log contribution for point sharing ----
    if (Damage > 0.0f)
    {
        Purge_Expired_Damage_Logs();

        // Only track damage against vehicles, soldiers and buildings
        bool IsVehicle  = (Victim->As_VehicleGameObj()  != NULL);
        bool IsSoldier  = (Victim->As_SoldierGameObj()  != NULL);
        bool IsBuilding = (Victim->As_BuildingGameObj() != NULL);
        if (!IsVehicle && !IsSoldier && !IsBuilding) return;

        // Resolve damaging player and whether they are in a vehicle
        StringClass DamagerName;
        int         DamagerTeam  = -1;
        bool        DamagerInVeh = false;
        if (SoldierGameObj *DS = Damager->As_SoldierGameObj())
        {
            if (cPlayer *DP = DS->Get_Player())
            {
                Get_Name_From_Player(DP, DamagerName);
                DamagerTeam  = DP->Get_Player_Type();
                DamagerInVeh = (DS->Get_Vehicle() != NULL);
            }
        }
        else if (VehicleGameObj *DV = Damager->As_VehicleGameObj())
        {
            SoldierGameObj *Driver = DV->Get_Driver();
            if (Driver)
            {
                if (cPlayer *DP = Driver->Get_Player())
                {
                    Get_Name_From_Player(DP, DamagerName);
                    DamagerTeam  = DP->Get_Player_Type();
                    DamagerInVeh = true;
                }
            }
        }

        if (!DamagerName.Get_Length()) return;
        if (Is_Ignored_Player(DamagerName.Peek_Buffer())) return;

        // Skip friendly damage
        if (DamagerTeam != -1 && DamagerTeam == Victim->Get_Player_Type()) return;

        if (IsBuilding)
        {
            // Award building damage points directly — no log needed
            float Rate = DamagerInVeh ? m_MVPWeightBuildingDamageVehicle
                                      : m_MVPWeightBuildingDamage;
            float Points = Damage * Rate;
            if (Points > 0.0f)
            {
                DARankSession *S = Get_Or_Create_Session(DamagerName.Peek_Buffer(), DamagerTeam);
                if (S) S->BuildingDamagePoints += Points;
            }
        }
        else
        {
            // Vehicle and infantry — log for proportional kill point sharing
            int NetworkID = Victim->Get_Network_ID();
            if (NetworkID != 0)
                Log_Damage(NetworkID, DamagerName.Peek_Buffer(), Damage);
        }

        return;
    }

    // ---- Negative damage — repairs ----
    if (Damage >= 0.0f) return;

    cPlayer *Repairer = NULL;
    if (SoldierGameObj *DS = Damager->As_SoldierGameObj())
        Repairer = DS->Get_Player();

    if (!Repairer) return;

    if (Repairer->Get_Player_Type() != Victim->Get_Player_Type()) return;

    StringClass Name;
    Get_Name_From_Player(Repairer, Name);
    if (!Name.Get_Length()) return;
    if (Is_Ignored_Player(Name.Peek_Buffer())) return;

    float RepairAmount = -Damage;

    DARankSession *S = Get_Or_Create_Session(Name.Peek_Buffer(), Repairer->Get_Player_Type());

    if (Victim->As_BuildingGameObj())
    {
        float Remaining = m_RepairCapBuilding - S->BuildingRepairPoints;
        if (Remaining > 0.0f)
            S->BuildingRepairPoints += (RepairAmount < Remaining ? RepairAmount : Remaining);
    }
    else if (Victim->As_VehicleGameObj())
    {
        float Remaining = m_RepairCapVehicle - S->VehicleRepairPoints;
        if (Remaining > 0.0f)
            S->VehicleRepairPoints += (RepairAmount < Remaining ? RepairAmount : Remaining);
    }
}

// =============================================================================
//  Track which players are currently on a paid character.
// =============================================================================
void DARanksPlugin::Character_Purchase_Event(cPlayer *Player, float Cost,const SoldierGameObjDef *Item)
{
    if (!Player || !Item) return;
    StringClass Name;
    Get_Name_From_Player(Player, Name);
    if (!Name.Get_Length()) return;
    if (Is_Ignored_Player(Name.Peek_Buffer())) return;

    // Track purchase in stats
    DARankSession *CSess = Get_Or_Create_Session(Name.Peek_Buffer(), Player->Get_Player_Type());
    if (CSess)
        Add_Preset_Stat(CSess->CharactersBought, Item->Get_Name());

    // Update paid char list for kill/death gating
    for (int i = 0; i < m_PaidCharPlayers.Count(); i++)
        if (m_PaidCharPlayers[i].Name == Name) { m_PaidCharPlayers.Delete(i); break; }
    if (Cost > 0.0f)
        m_PaidCharPlayers.Add(DARankPaidChar(Name.Peek_Buffer(), Cost));
}

// =============================================================================
//  Vehicle_Purchase_Event
// =============================================================================
void DARanksPlugin::Vehicle_Purchase_Event(cPlayer *Player, float Cost,const VehicleGameObjDef *Item)
{
    if (!Player || !Item) return;
    StringClass Name;
    Get_Name_From_Player(Player, Name);
    if (!Name.Get_Length()) return;
    if (Is_Ignored_Player(Name.Peek_Buffer())) return;
    DARankSession *VSess2 = Get_Or_Create_Session(Name.Peek_Buffer(), Player->Get_Player_Type());
    if (VSess2)
        Add_Preset_Stat(VSess2->VehiclesBought, Item->Get_Name());

    // Store/update the preset->cost mapping so Kill_Event can look it up
    if (Cost > 0.0f)
    {
        const char *Preset = Item->Get_Name();
        for (int i = 0; i < m_VehicleCosts.Count(); i++)
        {
            if (m_VehicleCosts[i].Name == Preset)
            {
                m_VehicleCosts[i].Cost = Cost;
                return;
            }
        }
        m_VehicleCosts.Add(DARankPaidChar(Preset, Cost));
    }
}

bool DARanksPlugin::Mini_Stats_Chat_Command(cPlayer *Player, const DATokenClass &Text,TextMessageEnum)
{
    if (!Player) return false;

    cPlayer *TargetPlayer = Player;
    DARankRecord *Record = NULL;
    StringClass Name;
    if (Text.Size() >= 2)
    {
        TargetPlayer = Match_Player(Player, Text[1], false, true);
        if (TargetPlayer)
        {
            Get_Name_From_Player(TargetPlayer, Name);
        }
        else
        {
            Record = Find_Record_By_Query(Text[1]);
            if (Record)
                Name = Record->Name;
            else
                Name = Text[1];
        }
    }
    else
    {
        Get_Name_From_Player(TargetPlayer, Name);
    }
    if (!Name.Get_Length())
    {
        DA::Page_Player(Player, "Rank: No match found for %s.", Text.Size() >= 2 ? Text[1] : "?");
        return false;
    }

    if (!Record)
        Record = Find_Record(Name.Peek_Buffer());

    const DAGlobalRankRecord *GlobalRecord = Find_Global_Record(Name.Peek_Buffer());
    if (!Record && !GlobalRecord)
    {
        GlobalRecord = Find_Global_Record_By_Query(Name.Peek_Buffer());
        if (GlobalRecord)
            Name = GlobalRecord->Name;
    }

    if (!Record)
        Record = Find_Record(Name.Peek_Buffer());
    if (!GlobalRecord)
        GlobalRecord = Find_Global_Record(Name.Peek_Buffer());

    if (!Record && !GlobalRecord)
    {
        DA::Page_Player(Player, "Rank - No entry found for %s.",
                        Name.Peek_Buffer());
        return false;
    }

    int MonthlyRank = Record ? Get_Record_Rank(Record) : 0;
    int GlobalRank  = GlobalRecord ? Get_Global_Record_Rank(GlobalRecord) : 0;
    float MonthlyRankPoints = Record ? Record->TotalRankPoints : 0.0f;
    float GlobalRankPoints  = GlobalRecord ? GlobalRecord->RankPoints : 0.0f;

    if (Record)
      DA::Page_Player(Player, "Rank: %s is ranked %d with %.0f total rank points and %d with %.0f monthly points",Name.Peek_Buffer(),GlobalRank, GlobalRankPoints,MonthlyRank, MonthlyRankPoints);
    return false;
}

static int Sum_Preset_Counts(const DynamicVectorClass<DARankPresetStat> &Stats)
{
    int Total = 0;
    for (int i = 0; i < Stats.Count(); i++)
        Total += Stats[i].Count;
    return Total;
}

bool DARanksPlugin::Main_Stats_Chat_Command(cPlayer *Player, const DATokenClass &Text, TextMessageEnum)
{
    if (!Player) return false;

    cPlayer *TargetPlayer = Player;
    DARankRecord *Record = NULL;
    StringClass Name;
    if (Text.Size() >= 2)
    {
        TargetPlayer = Match_Player(Player, Text[1], false, true);
        if (TargetPlayer)
            Get_Name_From_Player(TargetPlayer, Name);
        else
        {
            Record = Find_Record_By_Query(Text[1]);
            if (Record)
                Name = Record->Name;
            else
                Name = Text[1];
        }
    }
    else
    {
        Get_Name_From_Player(TargetPlayer, Name);
    }

    if (!Name.Get_Length())
    {
        DA::Page_Player(Player, "Stats: No match found for %s.", Text.Size() >= 2 ? Text[1] : "?");
        return false;
    }

    if (!Record)
        Record = Find_Record(Name.Peek_Buffer());

    const DAGlobalRankRecord *GlobalRecord = Find_Global_Record(Name.Peek_Buffer());
    if (!Record && !GlobalRecord)
    {
        GlobalRecord = Find_Global_Record_By_Query(Name.Peek_Buffer());
        if (GlobalRecord)
            Name = GlobalRecord->Name;
    }

    if (!Record)
        Record = Find_Record(Name.Peek_Buffer());
    if (!GlobalRecord)
        GlobalRecord = Find_Global_Record(Name.Peek_Buffer());

    if (!Record)
    {
        DA::Page_Player(Player, "Stats - No monthly entry found for %s.", Name.Peek_Buffer());
        return false;
    }

    int MonthlyRank = Get_Record_Rank(Record);
    int GlobalRank  = GlobalRecord ? Get_Global_Record_Rank(GlobalRecord) : 0;
    float KD = (Record->TotalDeaths > 0)
             ? (float)Record->TotalKills / (float)Record->TotalDeaths
             : (float)Record->TotalKills;

    DA::Page_Player(Player,
        "Stats: %s | Global Rank %d (%.0f pts) | Monthly Rank %d (%.0f pts)",
        Name.Peek_Buffer(), GlobalRank, GlobalRecord ? GlobalRecord->RankPoints : 0.0f,
        MonthlyRank, Record->TotalRankPoints);
    DA::Page_Player(Player,
        "Score %.0f | Kills %d | Deaths %d | KD %.2f | MVP %d | Games %d",
        Record->TotalScore, Record->TotalKills, Record->TotalDeaths, KD, Record->MVP, Record->Games);
    DA::Page_Player(Player,
        "GDI %d | Nod %d | Chars Bought %d | Vehicles Bought %d",
        Record->GamesGDI, Record->GamesNod,
        Sum_Preset_Counts(Record->CharactersBought),
        Sum_Preset_Counts(Record->VehiclesBought));
    DA::Page_Player(Player,
        "Inf Kills %d | Veh Kills %d | Bld Kills %d | Veh Lost %d",
        Sum_Preset_Counts(Record->InfantryKilled),
        Sum_Preset_Counts(Record->VehiclesKilled),
        Sum_Preset_Counts(Record->BuildingsKilled),
        Sum_Preset_Counts(Record->VehiclesLost));

    return false;
}

// =============================================================================
//  !top command - shows top 5 players by rank points
// =============================================================================
bool DARanksPlugin::Top_Chat_Command(cPlayer *Player, const DATokenClass &Text, TextMessageEnum)
{
    if (!Player) return false;

    int ShowCount = 5;
    if (Text.Size() >= 2)
    {
        int Requested = atoi(Text[1]);
        if (Requested > 0)
            ShowCount = Requested;
        if (ShowCount > 10)
            ShowCount = 10;
    }

    DynamicVectorClass<DARankRecord*> Sorted;
    for (int i = 0; i < m_Records.Count(); i++)
        Sorted.Add(m_Records[i]);

    for (int i = 1; i < Sorted.Count(); i++)
    {
        DARankRecord *Key = Sorted[i];
        int j = i - 1;
        while (j >= 0 && Sorted[j]->TotalRankPoints < Key->TotalRankPoints)
        {
            Sorted[j + 1] = Sorted[j];
            j--;
        }
        Sorted[j + 1] = Key;
    }

    int Display = ShowCount < Sorted.Count() ? ShowCount : Sorted.Count();
    if (Display <= 0)
    {
        DA::Page_Player(Player, "Top - No monthly rank entries found.");
        return false;
    }

    for (int i = 0; i < Display; i++)
    {
        DARankRecord *R = Sorted[i];
        float KD = (R->TotalDeaths > 0)
                 ? (float)R->TotalKills / (float)R->TotalDeaths
                 : (float)R->TotalKills;
        DA::Page_Player(Player,
            "#%d %s | Pts %.0f | Score %.0f | K %d | D %d | KD %.2f | MVP %d | G %d",
            i + 1, R->Name.Peek_Buffer(), R->TotalRankPoints, R->TotalScore,
            R->TotalKills, R->TotalDeaths, KD, R->MVP, R->Games);
    }

    return false;
}

// =============================================================================
//  Session / Record management
// =============================================================================
DARankSession *DARanksPlugin::Find_Session(const char *Name)
{
    for (int i = 0; i < m_Session.Count(); i++)
        if (m_Session[i].Name == Name)
            return &m_Session[i];
    return NULL;
}

DARankSession *DARanksPlugin::Get_Or_Create_Session(const char *Name, int Team)
{
    if (!Name || !*Name || Is_Ignored_Player(Name))
        return NULL;

    DARankSession *S = Find_Session(Name);
    if (!S)
    {
        DARankSession NewSession(Name, Team);
        m_Session.Add(NewSession);
        S = &m_Session[m_Session.Count() - 1];
    }
    else if (Team != -1)
    {
        S->Team = Team;
    }
    return S;
}

void DARanksPlugin::Load_Ignore_List()
{
    m_IgnoredPlayers.Delete_All();

    FILE *F = NULL;
    fopen_s(&F, m_IgnorePath.Peek_Buffer(), "r");
    if (!F) return;

    char Line[256];
    while (fgets(Line, sizeof(Line), F))
    {
        int Len = (int)strlen(Line);
        while (Len > 0 && (Line[Len - 1] == '\n' || Line[Len - 1] == '\r' || Line[Len - 1] == ' ' || Line[Len - 1] == '\t'))
            Line[--Len] = '\0';

        char *P = Line;
        while (*P == ' ' || *P == '\t') P++;
        if (*P)
            m_IgnoredPlayers.Add(StringClass(P));
    }

    fclose(F);
}

void DARanksPlugin::Save_Ignore_List() const
{
    _mkdir("data");
    FILE *F = NULL;
    fopen_s(&F, m_IgnorePath.Peek_Buffer(), "w");
    if (!F)
        return;

    for (int i = 0; i < m_IgnoredPlayers.Count(); i++)
        fprintf(F, "%s\n", m_IgnoredPlayers[i].Peek_Buffer());

    fclose(F);
}

bool DARanksPlugin::Is_Ignored_Player(const char *Name) const
{
    if (!Name || !*Name) return false;

    for (int i = 0; i < m_IgnoredPlayers.Count(); i++)
        if (_stricmp(m_IgnoredPlayers[i].Peek_Buffer(), Name) == 0)
            return true;

    return false;
}

DARankRecord *DARanksPlugin::Find_Record(const char *Name)
{
    for (int i = 0; i < m_Records.Count(); i++)
        if (_stricmp(m_Records[i]->Name.Peek_Buffer(), Name) == 0)
            return m_Records[i];
    return NULL;
}

DARankRecord *DARanksPlugin::Get_Or_Create(const char *Name)
{
    DARankRecord *R = Find_Record(Name);
    if (!R)
    {
        R = new DARankRecord();
        R->Name = Name;
        m_Records.Add(R);
    }
    return R;
}

DAGlobalRankRecord *DARanksPlugin::Find_Global_Record(const char *Name)
{
    for (int i = 0; i < m_GlobalRecords.Count(); i++)
        if (_stricmp(m_GlobalRecords[i].Name.Peek_Buffer(), Name) == 0)
            return &m_GlobalRecords[i];
    return NULL;
}

const DAGlobalRankRecord *DARanksPlugin::Find_Global_Record(const char *Name) const
{
    for (int i = 0; i < m_GlobalRecords.Count(); i++)
        if (_stricmp(m_GlobalRecords[i].Name.Peek_Buffer(), Name) == 0)
            return &m_GlobalRecords[i];
    return NULL;
}

DAGlobalRankRecord *DARanksPlugin::Get_Or_Create_Global_Record(const char *Name)
{
    DAGlobalRankRecord *R = Find_Global_Record(Name);
    if (!R)
    {
        DAGlobalRankRecord NewRecord(Name, 0.0f);
        m_GlobalRecords.Add(NewRecord);
        R = &m_GlobalRecords[m_GlobalRecords.Count() - 1];
    }
    return R;
}


// =============================================================================
//  Load_From_JSON
// =============================================================================
void DARanksPlugin::Load_From_JSON()
{
    FILE *F = NULL;
    fopen_s(&F, m_JsonPath.Peek_Buffer(), "r");
    if (!F) return;

    DARankRecord *Cur        = NULL;
    char          Line[2048];
    char          CurSection[64] = "";

    while (fgets(Line, sizeof(Line), F))
    {
        int Len = (int)strlen(Line);
        while (Len > 0 && (Line[Len-1] == '\n' || Line[Len-1] == '\r'))
            Line[--Len] = '\0';

        const char *P = Line;
        while (*P == ' ' || *P == '\t') P++;
        if (!*P || *P == '[' || *P == ']') continue;

        if (strcmp(P, "{") == 0)
        {
            Cur = NULL;
            CurSection[0] = '\0';
            continue;
        }

        if (P[0] == '}')
        {
            CurSection[0] = '\0';
            Cur = NULL;
            continue;
        }

        if (*P != '"') continue;
        P++;

        char Key[256] = "";
        int  Ki = 0;
        while (*P && *P != '"' && Ki < (int)sizeof(Key)-1)
            Key[Ki++] = *P++;
        Key[Ki] = '\0';
        if (*P == '"') P++;

        while (*P == ':' || *P == ' ') P++;

        const char *ValStart = P;

        if (strchr(ValStart, '{'))
        {
            strncpy_s(CurSection, sizeof(CurSection), Key, _TRUNCATE);
            ValStart = strchr(ValStart, '{');
            if (!ValStart) continue;
            ValStart++;
            while (*ValStart == ' ') ValStart++;
        }

        if (!Cur && strcmp(Key, "PlayerName") == 0)
        {
            if (*ValStart == '"')
            {
                ValStart++;
                char Name[256] = "";
                int  Ni = 0;
                while (*ValStart && *ValStart != '"' && Ni < (int)sizeof(Name)-1)
                    Name[Ni++] = *ValStart++;
                Name[Ni] = '\0';
                Cur = Get_Or_Create(Name);
                CurSection[0] = '\0';
            }
            continue;
        }

        if (!Cur) continue;

        if (CurSection[0] == '\0')
        {
            int   IVal = atoi(ValStart);
            float FVal = (float)atof(ValStart);

            if      (strcmp(Key,"TotalRankPoints")  == 0) Cur->TotalRankPoints  = FVal;
            else if (strcmp(Key,"TotalScore")       == 0) Cur->TotalScore       = FVal;
            else if (strcmp(Key,"TotalKills")       == 0) Cur->TotalKills       = IVal;
            else if (strcmp(Key,"TotalDeaths")      == 0) Cur->TotalDeaths      = IVal;
            else if (strcmp(Key,"MVP")              == 0) Cur->MVP               = IVal;
            else if (strcmp(Key,"Games")            == 0) Cur->Games             = IVal;
            else if (strcmp(Key,"GDI")              == 0) Cur->GamesGDI          = IVal;
            else if (strcmp(Key,"NOD")              == 0) Cur->GamesNod          = IVal;
            continue;
        }

        {
            const char *Scan = ValStart;
            while (*Scan && *Scan != '}')
            {
                while (*Scan == ' ' || *Scan == ',') Scan++;
                if (!*Scan || *Scan == '}') break;
                if (*Scan != '"') { Scan++; continue; }
                Scan++;

                char Preset[256] = "";
                int  Pi = 0;
                while (*Scan && *Scan != '"' && Pi < (int)sizeof(Preset)-1)
                    Preset[Pi++] = *Scan++;
                Preset[Pi] = '\0';
                if (*Scan == '"') Scan++;

                while (*Scan == ':' || *Scan == ' ') Scan++;
                int Count = atoi(Scan);
                while (*Scan && *Scan != ',' && *Scan != '}') Scan++;

                if (Preset[0] && Count > 0)
                {
                    DynamicVectorClass<DARankPresetStat> *Vec = NULL;
                    if      (strcmp(CurSection,"CharactersBought") == 0) Vec = &Cur->CharactersBought;
                    else if (strcmp(CurSection,"VehiclesBought")   == 0) Vec = &Cur->VehiclesBought;
                    else if (strcmp(CurSection,"InfantryKilled")   == 0) Vec = &Cur->InfantryKilled;
                    else if (strcmp(CurSection,"CharactersLost")   == 0) Vec = &Cur->CharactersLost;
                    else if (strcmp(CurSection,"VehiclesKilled")   == 0) Vec = &Cur->VehiclesKilled;
                    else if (strcmp(CurSection,"BuildingsKilled")  == 0) Vec = &Cur->BuildingsKilled;
                    else if (strcmp(CurSection,"VehiclesLost")     == 0) Vec = &Cur->VehiclesLost;

                    if (Vec) Add_Preset_Stat(*Vec, Preset, Count);
                }
            }
        }
    }

    fclose(F);

    if (m_Records.Count() > 0)
        Save_Stats();
}

void DARanksPlugin::Load_Global_Rank_Points()
{
    m_GlobalRecords.Delete_All();

    FILE *F = NULL;
    fopen_s(&F, m_GlobalRankPath.Peek_Buffer(), "r");
    if (!F) return;

    char  Line[2048];
    char  CurrentName[256] = "";
    int   CurrentRank      = 0;
    float CurrentPoints    = 0.0f;
    bool  HaveName         = false;
    bool  HaveRank         = false;
    bool  HavePoints       = false;

    while (fgets(Line, sizeof(Line), F))
    {
        int Len = (int)strlen(Line);
        while (Len > 0 && (Line[Len-1] == '\n' || Line[Len-1] == '\r'))
            Line[--Len] = '\0';

        const char *P = Line;
        while (*P == ' ' || *P == '\t') P++;
        if (!*P || *P != '"') continue;

        P++;
        char Key[256] = "";
        int  Ki = 0;
        while (*P && *P != '"' && Ki < (int)sizeof(Key)-1)
            Key[Ki++] = *P++;
        Key[Ki] = '\0';
        if (*P == '"') P++;

        while (*P == ':' || *P == ' ') P++;

        if (strcmp(Key, "PlayerName") == 0)
        {
            if (*P == '"') P++;
            int I = 0;
            while (*P && *P != '"' && I < (int)sizeof(CurrentName)-1)
                CurrentName[I++] = *P++;
            CurrentName[I] = '\0';
            HaveName = (CurrentName[0] != '\0');
        }
        else if (strcmp(Key, "RankPoints") == 0)
        {
            CurrentPoints = (float)atof(P);
            HavePoints    = true;
        }
        else if (strcmp(Key, "Rank") == 0)
        {
            CurrentRank = atoi(P);
            HaveRank    = true;
        }

        if (HaveName && HavePoints)
        {
            DAGlobalRankRecord *Record = Get_Or_Create_Global_Record(CurrentName);
            Record->Rank       = HaveRank ? CurrentRank : 0;
            Record->RankPoints = CurrentPoints;
            CurrentName[0]     = '\0';
            CurrentRank        = 0;
            CurrentPoints      = 0.0f;
            HaveName           = false;
            HaveRank           = false;
            HavePoints         = false;
        }
    }

    fclose(F);
}

void DARanksPlugin::Save_Global_Rank_Points()
{
    for (int i = 1; i < m_GlobalRecords.Count(); i++)
    {
        DAGlobalRankRecord Key = m_GlobalRecords[i];
        int j = i - 1;
        while (j >= 0 && m_GlobalRecords[j].RankPoints < Key.RankPoints)
        {
            m_GlobalRecords[j+1] = m_GlobalRecords[j];
            j--;
        }
        m_GlobalRecords[j+1] = Key;
    }

    _mkdir("data");
    FILE *F = NULL;
    fopen_s(&F, m_GlobalRankPath.Peek_Buffer(), "w");
    if (!F)
    {
       DALogManager::Write_Log("[Ranks] ERROR: Could not open %s for writing\n",m_GlobalRankPath.Peek_Buffer());
        return;
    }

    fprintf(F, "{\n  \"players\": [\n");
    for (int i = 0; i < m_GlobalRecords.Count(); i++)
    {
        m_GlobalRecords[i].Rank = i + 1;
        char NameEsc[512];
        JSON_Escape(m_GlobalRecords[i].Name.Peek_Buffer(), NameEsc, sizeof(NameEsc));
        fprintf(F, "    {\n");
        fprintf(F, "      \"PlayerName\": \"%s\",\n", NameEsc);
        fprintf(F, "      \"Rank\": %d,\n", m_GlobalRecords[i].Rank);
        fprintf(F, "      \"RankPoints\": %.0f\n", m_GlobalRecords[i].RankPoints);
        fprintf(F, "    }%s\n", (i == m_GlobalRecords.Count() - 1) ? "" : ",");
    }
    fprintf(F, "  ]\n}\n");
    fclose(F);
}

void DARanksPlugin::Merge_Monthly_Into_Global()
{
    for (int i = 0; i < m_Records.Count(); i++)
    {
        DARankRecord *Monthly = m_Records[i];
        if (!Monthly || Monthly->TotalRankPoints <= 0.0f)
            continue;

        DAGlobalRankRecord *Global = Get_Or_Create_Global_Record(Monthly->Name.Peek_Buffer());
        Global->RankPoints += Monthly->TotalRankPoints;
    }
}

void DARanksPlugin::Remove_Zero_Point_Records()
{
    for (int i = m_Records.Count() - 1; i >= 0; i--)
    {
        DARankRecord *R = m_Records[i];
        if (!R)
            continue;

        if (R->TotalRankPoints <= 0.0f)
        {
            delete R;
            m_Records.Delete(i);
        }
    }
}

// =============================================================================
//  Save / Load
// =============================================================================
void DARanksPlugin::Save_Stats()
{
    Remove_Zero_Point_Records();
    _mkdir("data");
    FILE *F = NULL;
    fopen_s(&F, m_DataPath.Peek_Buffer(), "w");
    if (!F)
    {
        DALogManager::Write_Log("[Ranks] ERROR: Could not open %s for writing\n",m_DataPath.Peek_Buffer());
        return;
    }
    DALogManager::Write_Log("[Ranks] Saving stats to %s\n", m_DataPath.Peek_Buffer());

    fprintf(F, "# DARanks data\n");

    for (int i = 0; i < m_Records.Count(); i++)
    {
        DARankRecord *R = m_Records[i];
        char Esc[512];
        JSON_Escape(R->Name.Peek_Buffer(), Esc, sizeof(Esc));

        fprintf(F, "P:%s\n",   Esc);
        fprintf(F, "TRP:%.2f\n",R->TotalRankPoints);
        fprintf(F, "TS:%.2f\n",R->TotalScore);
        fprintf(F, "TK:%d\n",  R->TotalKills);
        fprintf(F, "TD:%d\n",  R->TotalDeaths);
        fprintf(F, "MVP:%d\n", R->MVP);
        fprintf(F, "G:%d\n",   R->Games);
        fprintf(F, "GG:%d\n",  R->GamesGDI);
        fprintf(F, "GN:%d\n",  R->GamesNod);

#define SAVE_VEC(Tag, Vec) \
        for (int j = 0; j < R->Vec.Count(); j++) \
            fprintf(F, Tag ":%s:%d\n", \
                    R->Vec[j].Preset.Peek_Buffer(), R->Vec[j].Count);

        SAVE_VEC("CB",  CharactersBought)
        SAVE_VEC("VB2", VehiclesBought)
        SAVE_VEC("VI",  InfantryKilled)
        SAVE_VEC("CL",  CharactersLost)
        SAVE_VEC("VV",  VehiclesKilled)
        SAVE_VEC("BK",  BuildingsKilled)
        SAVE_VEC("DV",  VehiclesLost)
#undef SAVE_VEC

        fprintf(F, "---\n");
    }
    fclose(F);
}

void DARanksPlugin::Load_Stats()
{
    FILE *F = NULL;
    fopen_s(&F, m_DataPath.Peek_Buffer(), "r");
    if (!F) return;

    DARankRecord *Cur = NULL;
    char Line[2048];

    while (fgets(Line, sizeof(Line), F))
    {
        int Len = (int)strlen(Line);
        while (Len > 0 && (Line[Len-1] == '\n' || Line[Len-1] == '\r'))
            Line[--Len] = '\0';

        if (Line[0] == '#' || Len == 0)    continue;
        if (strncmp(Line, "---", 3) == 0)  { Cur = NULL; continue; }

        char *Sep1 = strchr(Line, ':');
        if (!Sep1) continue;
        *Sep1 = '\0';
        const char *Tag  = Line;
        const char *Rest = Sep1 + 1;

        if (strcmp(Tag, "P") == 0) { Cur = Get_Or_Create(Rest); continue; }
        if (!Cur) continue;

        if      (strcmp(Tag,"TRP") == 0) Cur->TotalRankPoints  = (float)atof(Rest);
        else if (strcmp(Tag,"TS")  == 0) Cur->TotalScore       = (float)atof(Rest);
        else if (strcmp(Tag,"TK")  == 0) Cur->TotalKills       = atoi(Rest);
        else if (strcmp(Tag,"TD")  == 0) Cur->TotalDeaths      = atoi(Rest);
        else if (strcmp(Tag,"MVP") == 0) Cur->MVP               = atoi(Rest);
        else if (strcmp(Tag,"G")   == 0) Cur->Games             = atoi(Rest);
        else if (strcmp(Tag,"GG")  == 0) Cur->GamesGDI          = atoi(Rest);
        else if (strcmp(Tag,"GN")  == 0) Cur->GamesNod          = atoi(Rest);
        else
        {
            char PresetBuf[512];
            strncpy_s(PresetBuf, sizeof(PresetBuf), Rest, _TRUNCATE);
            char *Sep2 = strrchr(PresetBuf, ':');
            if (!Sep2) continue;
            *Sep2 = '\0';
            const char *Preset = PresetBuf;
            int         Count  = atoi(Sep2 + 1);

            if      (strcmp(Tag,"CB")  == 0) Add_Preset_Stat(Cur->CharactersBought, Preset, Count);
            else if (strcmp(Tag,"VB2") == 0) Add_Preset_Stat(Cur->VehiclesBought,   Preset, Count);
            else if (strcmp(Tag,"VI")  == 0) Add_Preset_Stat(Cur->InfantryKilled,   Preset, Count);
            else if (strcmp(Tag,"CL")  == 0) Add_Preset_Stat(Cur->CharactersLost,   Preset, Count);
            else if (strcmp(Tag,"VV")  == 0) Add_Preset_Stat(Cur->VehiclesKilled,   Preset, Count);
            else if (strcmp(Tag,"BK")  == 0) Add_Preset_Stat(Cur->BuildingsKilled,  Preset, Count);
            else if (strcmp(Tag,"DV")  == 0) Add_Preset_Stat(Cur->VehiclesLost,     Preset, Count);
        }
    }
    fclose(F);
}

// =============================================================================
//  JSON Export
// =============================================================================
void DARanksPlugin::Export_JSON()
{
    Remove_Zero_Point_Records();
    for (int i = 0; i < m_Records.Count(); i++)
    {
        DARankRecord *R = m_Records[i];
        R->TotalKD = (R->TotalDeaths > 0)
                     ? (float)R->TotalKills / (float)R->TotalDeaths
                     : (float)R->TotalKills;
    }

    for (int i = 1; i < m_Records.Count(); i++)
    {
        DARankRecord *Key = m_Records[i];
        int j = i - 1;
        while (j >= 0 && m_Records[j]->TotalRankPoints < Key->TotalRankPoints)
        {
            m_Records[j+1] = m_Records[j];
            j--;
        }
        m_Records[j+1] = Key;
    }

    _mkdir("data");
    FILE *F = NULL;
    fopen_s(&F, m_JsonPath.Peek_Buffer(), "w");
    if (!F)
    {
       DALogManager::Write_Log("[Ranks] ERROR: Could not open %s for writing\n",
                       m_JsonPath.Peek_Buffer());
        return;
    }
    DALogManager::Write_Log("[Ranks] Exporting JSON to %s (%d players)\n",
                   m_JsonPath.Peek_Buffer(), m_Records.Count());

    const char *I1 = "  ";
    const char *I2 = "    ";

    fprintf(F, "{\n  \"players\": [\n");

    for (int i = 0; i < m_Records.Count(); i++)
    {
        DARankRecord *R    = m_Records[i];
        bool          Last = (i == m_Records.Count() - 1);

        fprintf(F, "%s{\n", I1);
        JString(F, "PlayerName",       R->Name.Peek_Buffer(), I2, false);
        JInt   (F, "Rank",             i + 1,              I2, false);
        JFloat (F, "TotalRankPoints",  R->TotalRankPoints, I2, false);
        JFloat (F, "TotalScore",       R->TotalScore,      I2, false);
        JInt   (F, "TotalKills",       R->TotalKills,      I2, false);
        JInt   (F, "TotalDeaths",      R->TotalDeaths,     I2, false);
        JFloat (F, "TotalKD",          R->TotalKD,         I2, false);
        JInt   (F, "MVP",              R->MVP,             I2, false);
        JInt   (F, "Games",            R->Games,           I2, false);
        JInt   (F, "GDI",              R->GamesGDI,        I2, false);
        JInt   (F, "NOD",              R->GamesNod,        I2, false);

        JSON_PresetArray(F, "CharactersBought", R->CharactersBought, I2, false);
        JSON_PresetArray(F, "VehiclesBought",   R->VehiclesBought,   I2, false);
        JSON_PresetArray(F, "InfantryKilled",   R->InfantryKilled,   I2, false);
        JSON_PresetArray(F, "CharactersLost",   R->CharactersLost,   I2, false);
        JSON_PresetArray(F, "VehiclesKilled",   R->VehiclesKilled,   I2, false);
        JSON_PresetArray(F, "BuildingsKilled",  R->BuildingsKilled,  I2, false);
        JSON_PresetArray(F, "VehiclesLost",     R->VehiclesLost,     I2, true);

        fprintf(F, "%s}%s\n", I1, Last ? "" : ",");
    }

    fprintf(F, "  ]\n}\n");
    fclose(F);
}

void DARanksPlugin::Reset_Monthly_Data()
{
    if (The_Game()->Get_Current_Players() > 0)
    {
        Console_Output("[Ranks] ERROR: resetmonth may only be used when the server is empty.\n");
        return;
    }

    if (m_Records.Count() > 0)
    {
        SYSTEMTIME St;
        GetLocalTime(&St);

        char BackupPath[MAX_PATH] = "";
        const char *JsonPath = m_JsonPath.Peek_Buffer();
        const char *Slash1 = strrchr(JsonPath, '\\');
        const char *Slash2 = strrchr(JsonPath, '/');
        const char *Slash = Slash1;
        if (Slash2 && (!Slash1 || Slash2 > Slash1))
            Slash = Slash2;

        if (Slash)
        {
            int DirLen = (int)(Slash - JsonPath) + 1;
            strncpy_s(BackupPath, sizeof(BackupPath), JsonPath, DirLen);
            _snprintf_s(BackupPath + DirLen, sizeof(BackupPath) - DirLen, _TRUNCATE,
                "MonthlyRanks_%04d%02d%02d.json", St.wYear, St.wMonth, St.wDay);
        }
        else
        {
            _snprintf_s(BackupPath, sizeof(BackupPath), _TRUNCATE,
                "MonthlyRanks_%04d%02d%02d.json", St.wYear, St.wMonth, St.wDay);
        }

        if (CopyFileA(JsonPath, BackupPath, FALSE))
            Console_Output("[Ranks] Backed up monthly JSON to %s\n", BackupPath);
        else
            Console_Output("[Ranks] WARNING: Failed to back up monthly JSON to %s\n", BackupPath);
    }

    Load_Global_Rank_Points();
    Merge_Monthly_Into_Global();
    Save_Global_Rank_Points();

    for (int i = 0; i < m_Records.Count(); i++)
        delete m_Records[i];
    m_Records.Delete_All();

    m_Session.Delete_All();
    m_PaidCharPlayers.Delete_All();
    m_DamageLog.Delete_All();

    Save_Stats();
    Export_JSON();

    Console_Output("[Ranks] Monthly rank data has been reset.\n");
}

bool DARanksPlugin::Delete_Rank(const char *Name)
{
    if (!Name || !*Name) return false;

    StringClass ResolvedName = Name;
    if (DARankRecord *Monthly = Find_Record_By_Query(Name))
        ResolvedName = Monthly->Name;
    else if (const DAGlobalRankRecord *Global = Find_Global_Record_By_Query(Name))
        ResolvedName = Global->Name;

    bool Changed = false;

    for (int i = m_Records.Count() - 1; i >= 0; i--)
    {
        if (_stricmp(m_Records[i]->Name.Peek_Buffer(), ResolvedName.Peek_Buffer()) == 0)
        {
            delete m_Records[i];
            m_Records.Delete(i);
            Changed = true;
        }
    }

    for (int i = m_GlobalRecords.Count() - 1; i >= 0; i--)
    {
        if (_stricmp(m_GlobalRecords[i].Name.Peek_Buffer(), ResolvedName.Peek_Buffer()) == 0)
        {
            m_GlobalRecords.Delete(i);
            Changed = true;
        }
    }

    for (int i = m_Session.Count() - 1; i >= 0; i--)
    {
        if (_stricmp(m_Session[i].Name.Peek_Buffer(), ResolvedName.Peek_Buffer()) == 0)
        {
            m_Session.Delete(i);
            Changed = true;
        }
    }

    for (int i = m_PaidCharPlayers.Count() - 1; i >= 0; i--)
    {
        if (_stricmp(m_PaidCharPlayers[i].Name.Peek_Buffer(), ResolvedName.Peek_Buffer()) == 0)
            m_PaidCharPlayers.Delete(i);
    }

    if (Changed)
    {
        Save_Stats();
        Export_JSON();
        Save_Global_Rank_Points();
    }

    return Changed;
}

bool DARanksPlugin::Ignore_Rank(const char *Name)
{
    if (!Name || !*Name) return false;

    StringClass ResolvedName = Name;
    if (DARankRecord *Monthly = Find_Record_By_Query(Name))
        ResolvedName = Monthly->Name;
    else if (const DAGlobalRankRecord *Global = Find_Global_Record_By_Query(Name))
        ResolvedName = Global->Name;

    if (Is_Ignored_Player(ResolvedName.Peek_Buffer()))
        return false;

    Delete_Rank(ResolvedName.Peek_Buffer());
    m_IgnoredPlayers.Add(ResolvedName);
    Save_Ignore_List();
    return true;
}

bool DARanksPlugin::Unignore_Rank(const char *Name)
{
    if (!Name || !*Name) return false;

    for (int i = 0; i < m_IgnoredPlayers.Count(); i++)
    {
        if (_stricmp(m_IgnoredPlayers[i].Peek_Buffer(), Name) == 0)
        {
            m_IgnoredPlayers.Delete(i);
            Save_Ignore_List();
            return true;
        }
    }

    return false;
}

bool DARanksPlugin::Merge_Ranks(const char *TargetName, const DynamicVectorClass<StringClass> &SourceNames)
{
    if (!TargetName || !*TargetName || SourceNames.Count() == 0)
        return false;
    if (Is_Ignored_Player(TargetName))
        return false;

    bool Changed = false;
    DARankRecord *TargetMonthly = Get_Or_Create(TargetName);
    Get_Or_Create_Global_Record(TargetName);
    // Do NOT create a session unconditionally here — if TargetName is offline
    // it would create a zero-stat Team=-1 session that commits junk at game over.

    for (int i = 0; i < SourceNames.Count(); i++)
    {
        StringClass SourceName = SourceNames[i];
        if (_stricmp(SourceName.Peek_Buffer(), TargetName) == 0)
            continue;

        if (DARankRecord *SourceMonthly = Find_Record_By_Query(SourceName.Peek_Buffer()))
            SourceName = SourceMonthly->Name;
        else if (const DAGlobalRankRecord *SourceGlobal = Find_Global_Record_By_Query(SourceName.Peek_Buffer()))
            SourceName = SourceGlobal->Name;

        if (_stricmp(SourceName.Peek_Buffer(), TargetName) == 0)
            continue;

        for (int j = 0; j < m_Records.Count(); j++)
        {
            DARankRecord *Source = m_Records[j];
            if (_stricmp(Source->Name.Peek_Buffer(), SourceName.Peek_Buffer()) != 0)
                continue;

            if (Source != TargetMonthly)
            {
                TargetMonthly->TotalRankPoints += Source->TotalRankPoints;
                TargetMonthly->TotalKills += Source->TotalKills;
                TargetMonthly->TotalDeaths += Source->TotalDeaths;
                TargetMonthly->TotalScore += Source->TotalScore;
                TargetMonthly->MVP += Source->MVP;
                TargetMonthly->Games += Source->Games;
                TargetMonthly->GamesGDI += Source->GamesGDI;
                TargetMonthly->GamesNod += Source->GamesNod;
                Merge_Preset_Vector(TargetMonthly->CharactersBought, Source->CharactersBought);
                Merge_Preset_Vector(TargetMonthly->VehiclesBought, Source->VehiclesBought);
                Merge_Preset_Vector(TargetMonthly->InfantryKilled, Source->InfantryKilled);
                Merge_Preset_Vector(TargetMonthly->CharactersLost, Source->CharactersLost);
                Merge_Preset_Vector(TargetMonthly->VehiclesKilled, Source->VehiclesKilled);
                Merge_Preset_Vector(TargetMonthly->BuildingsKilled, Source->BuildingsKilled);
                Merge_Preset_Vector(TargetMonthly->VehiclesLost, Source->VehiclesLost);
                delete Source;
                m_Records.Delete(j);
                j--;
                Changed = true;
            }
        }

        for (int j = 0; j < m_GlobalRecords.Count(); j++)
        {
            if (_stricmp(m_GlobalRecords[j].Name.Peek_Buffer(), SourceName.Peek_Buffer()) != 0)
                continue;

            DAGlobalRankRecord *TargetGlobal = Get_Or_Create_Global_Record(TargetName);
            if (&m_GlobalRecords[j] != TargetGlobal)
            {
                TargetGlobal->RankPoints += m_GlobalRecords[j].RankPoints;
                m_GlobalRecords.Delete(j);
                j--;
                Changed = true;
            }
        }

        for (int j = 0; j < m_Session.Count(); j++)
        {
            if (_stricmp(m_Session[j].Name.Peek_Buffer(), SourceName.Peek_Buffer()) != 0)
                continue;

            DARankSession *TargetSession = Find_Session(TargetName);
            if (m_Session.Count() > j && &m_Session[j] != TargetSession)
            {
                if (!TargetSession)
                    TargetSession = Get_Or_Create_Session(TargetName, m_Session[j].Team);

                // Re-find source after potential reallocation from Get_Or_Create_Session
                DARankSession *SourceSess = Find_Session(SourceName.Peek_Buffer());
                if (!SourceSess) break;

                if (TargetSession)
                {
                    if (TargetSession->Team == -1) TargetSession->Team = SourceSess->Team;
                    TargetSession->Kills                 += SourceSess->Kills;
                    TargetSession->Deaths                += SourceSess->Deaths;
                    TargetSession->VehiclesDestroyed     += SourceSess->VehiclesDestroyed;
                    TargetSession->BuildingsDestroyed    += SourceSess->BuildingsDestroyed;
                    TargetSession->ScoreSaved            += SourceSess->ScoreSaved;
                    TargetSession->KillRankPoints        += SourceSess->KillRankPoints;
                    TargetSession->VehicleKillRankPoints += SourceSess->VehicleKillRankPoints;
                    TargetSession->BuildingDamagePoints  += SourceSess->BuildingDamagePoints;
                    TargetSession->BuildingRepairPoints  += SourceSess->BuildingRepairPoints;
                    TargetSession->VehicleRepairPoints   += SourceSess->VehicleRepairPoints;
                    TargetSession->DeathCostPoints       += SourceSess->DeathCostPoints;
                    TargetSession->VehicleLostCostPoints += SourceSess->VehicleLostCostPoints;
                    if (SourceSess->JoinTick < TargetSession->JoinTick)
                        TargetSession->JoinTick = SourceSess->JoinTick;
                    Merge_Preset_Vector(TargetSession->CharactersBought, SourceSess->CharactersBought);
                    Merge_Preset_Vector(TargetSession->VehiclesBought,   SourceSess->VehiclesBought);
                    Merge_Preset_Vector(TargetSession->InfantryKilled,   SourceSess->InfantryKilled);
                    Merge_Preset_Vector(TargetSession->CharactersLost,   SourceSess->CharactersLost);
                    Merge_Preset_Vector(TargetSession->VehiclesKilled,   SourceSess->VehiclesKilled);
                    Merge_Preset_Vector(TargetSession->BuildingsKilled,  SourceSess->BuildingsKilled);
                    Merge_Preset_Vector(TargetSession->VehiclesLost,     SourceSess->VehiclesLost);
                }

                // Re-find source index after potential reallocation
                for (int k = 0; k < m_Session.Count(); k++)
                {
                    if (_stricmp(m_Session[k].Name.Peek_Buffer(), SourceName.Peek_Buffer()) == 0)
                    {
                        m_Session.Delete(k);
                        break;
                    }
                }
                j--;
                Changed = true;
            }
        }

        for (int j = 0; j < m_PaidCharPlayers.Count(); j++)
        {
            if (_stricmp(m_PaidCharPlayers[j].Name.Peek_Buffer(), SourceName.Peek_Buffer()) == 0)
            {
                bool HaveTargetPaid = false;
                for (int k = 0; k < m_PaidCharPlayers.Count(); k++)
                {
                    if (_stricmp(m_PaidCharPlayers[k].Name.Peek_Buffer(), TargetName) == 0)
                    {
                        HaveTargetPaid = true;
                        if (m_PaidCharPlayers[j].Cost > m_PaidCharPlayers[k].Cost)
                            m_PaidCharPlayers[k].Cost = m_PaidCharPlayers[j].Cost;
                        break;
                    }
                }
                if (!HaveTargetPaid)
                    m_PaidCharPlayers.Add(DARankPaidChar(TargetName, m_PaidCharPlayers[j].Cost));

                m_PaidCharPlayers.Delete(j);
                j--;
                Changed = true;
            }
        }
    }

    if (Changed)
    {
        Save_Stats();
        Export_JSON();
        Save_Global_Rank_Points();
    }

    return Changed;
}


// =============================================================================
//  Damage log helpers
// =============================================================================
void DARanksPlugin::Purge_Expired_Damage_Logs()
{
    const DWORD PurgeIntervalMs = 5000;  // only purge once every 5 seconds
    const DWORD ExpireMs        = 300000;
    DWORD Now = GetTickCount();

    if (Now - m_LastDamageLogPurge < PurgeIntervalMs)
        return;
    m_LastDamageLogPurge = Now;

    for (int i = m_DamageLog.Count() - 1; i >= 0; i--)
    {
        if (!Commands->Find_Object(m_DamageLog[i].NetworkID) ||
            Now - m_DamageLog[i].LastDamageTick > ExpireMs)
            m_DamageLog.Delete(i);
    }
}

void DARanksPlugin::Log_Damage(int NetworkID, const char *PlayerName, float Damage)
{
    // Find existing log for this object
    for (int i = 0; i < m_DamageLog.Count(); i++)
    {
        if (m_DamageLog[i].NetworkID == NetworkID)
        {
            m_DamageLog[i].LastDamageTick = GetTickCount();
            // Find existing entry for this player
            for (int j = 0; j < m_DamageLog[i].Contributors.Count(); j++)
            {
                if (m_DamageLog[i].Contributors[j].Name == PlayerName)
                {
                    m_DamageLog[i].Contributors[j].Damage += Damage;
                    return;
                }
            }
            // New contributor to this object
            m_DamageLog[i].Contributors.Add(DARankDamageEntry(PlayerName, Damage));
            return;
        }
    }
    // New object
    DARankObjectDamageLog NewLog(NetworkID);
    NewLog.Contributors.Add(DARankDamageEntry(PlayerName, Damage));
    m_DamageLog.Add(NewLog);
}

void DARanksPlugin::Clear_Damage_Log(int NetworkID)
{
    for (int i = 0; i < m_DamageLog.Count(); i++)
    {
        if (m_DamageLog[i].NetworkID == NetworkID)
        {
            m_DamageLog.Delete(i);
            return;
        }
    }
}

float DARanksPlugin::Get_Total_Damage(int NetworkID)
{
    for (int i = 0; i < m_DamageLog.Count(); i++)
    {
        if (m_DamageLog[i].NetworkID == NetworkID)
        {
            float Total = 0.0f;
            for (int j = 0; j < m_DamageLog[i].Contributors.Count(); j++)
                Total += m_DamageLog[i].Contributors[j].Damage;
            return Total;
        }
    }
    return 0.0f;
}

void DARanksPlugin::Distribute_Kill_Points(int NetworkID, float TotalCost,
                                            const char *KillerName, int KillerTeam,
                                            const char *Reason, const char *Preset)
{
    float TotalDamage = Get_Total_Damage(NetworkID);

    // No damage log entry — award all points to the killer (world damage, instakill, etc)
    if (TotalDamage <= 0.0f)
    {
        DARankSession *KS = Get_Or_Create_Session(KillerName, KillerTeam);
        if (KS)
        {
            KS->KillRankPoints += TotalCost;
            if (m_DebugRankPoints)
            {
                for (SLNode<cPlayer> *N = Get_Player_List()->Head(); N; N = N->Next())
                {
                    cPlayer *P = N->Data();
                    if (!P) continue;
                    StringClass PName;
                    Get_Name_From_Player(P, PName);
                    if (PName == KillerName)
                    {
                        Debug_Rank_Point_Message(P,
                            "%s +%.2f rank points: %s (%s)",
                            KillerName, TotalCost, Reason ? Reason : "kill", Preset ? Preset : "?");
                        break;
                    }
                }
            }
        }
        return;
    }

    // Find the log for this object
    for (int i = 0; i < m_DamageLog.Count(); i++)
    {
        if (m_DamageLog[i].NetworkID != NetworkID) continue;

        // Snapshot contributor names and teams BEFORE any Get_Or_Create_Session call.
        // Get_Or_Create_Session may reallocate m_Session's internal buffer, which would
        // invalidate any DARankSession* obtained from Find_Session beforehand.
        struct KillContribSnapshot { StringClass Name; int Team; float Share; };
        DynamicVectorClass<KillContribSnapshot> Snapshots;
        for (int j = 0; j < m_DamageLog[i].Contributors.Count(); j++)
        {
            const DARankDamageEntry &E = m_DamageLog[i].Contributors[j];
            DARankSession *S = Find_Session(E.Name.Peek_Buffer());
            KillContribSnapshot Snap;
            Snap.Name  = E.Name;
            Snap.Team  = S ? S->Team : KillerTeam;
            Snap.Share = E.Damage / TotalDamage;
            Snapshots.Add(Snap);
        }

        for (int j = 0; j < Snapshots.Count(); j++)
        {
            KillContribSnapshot &Snap = Snapshots[j];
            float Points = TotalCost * Snap.Share;

            DARankSession *CS = Get_Or_Create_Session(Snap.Name.Peek_Buffer(), Snap.Team);
            if (CS)
            {
                CS->KillRankPoints += Points;
                if (m_DebugRankPoints)
                {
                    for (SLNode<cPlayer> *N = Get_Player_List()->Head(); N; N = N->Next())
                    {
                        cPlayer *P = N->Data();
                        if (!P) continue;
                        StringClass PName;
                        Get_Name_From_Player(P, PName);
                        if (PName == Snap.Name)
                        {
                            Debug_Rank_Point_Message(P,
                                "%s +%.2f rank points: %s share (%s, %.0f%%)",
                                Snap.Name.Peek_Buffer(), Points,
                                Reason ? Reason : "kill", Preset ? Preset : "?",
                                Snap.Share * 100.0f);
                            break;
                        }
                    }
                }
            }
        }
        return;
    }

    // Log entry exists but empty — give all to killer
    DARankSession *KS = Get_Or_Create_Session(KillerName, KillerTeam);
    if (KS)
    {
        KS->KillRankPoints += TotalCost;
        if (m_DebugRankPoints)
        {
            for (SLNode<cPlayer> *N = Get_Player_List()->Head(); N; N = N->Next())
            {
                cPlayer *P = N->Data();
                if (!P) continue;
                StringClass PName;
                Get_Name_From_Player(P, PName);
                if (PName == KillerName)
                {
                    Debug_Rank_Point_Message(P,
                        "%s +%.2f rank points: %s (%s)",
                        KillerName, TotalCost, Reason ? Reason : "kill", Preset ? Preset : "?");
                    break;
                }
            }
        }
    }
}

// =============================================================================
//  Static helpers
// =============================================================================
void DARanksPlugin::Add_Preset_Stat(DynamicVectorClass<DARankPresetStat> &V, const char *Preset, int Delta)
{
    for (int i = 0; i < V.Count(); i++)
    {
        if (V[i].Preset == Preset) { V[i].Count += Delta; return; }
    }
    DARankPresetStat S(Preset, Delta);
    V.Add(S);
}

void DARanksPlugin::Get_Name_From_Player(cPlayer *P, StringClass &Out)
{
    if (!P) return;
    char   Narrow[128] = "";
    size_t Converted   = 0;
    errno_t Err = wcstombs_s(&Converted, Narrow, sizeof(Narrow),
                              P->Get_Name().Peek_Buffer(), _TRUNCATE);
    if (Err == STRUNCATE)
        Console_Output("[Ranks] WARNING: Player name truncated to %d chars\n",
                       (int)(sizeof(Narrow) - 1));
    Out = Narrow;
}

void DARanksPlugin::Session_Note_Kill(const char *Name)
{
    DARankSession *S = Get_Or_Create_Session(Name);
    if (S) S->Kills++;
}

void DARanksPlugin::Session_Note_Vehicle_Kill(const char *Name)
{
    DARankSession *S = Get_Or_Create_Session(Name);
    if (S) S->VehiclesDestroyed++;
}

void DARanksPlugin::Session_Note_Building_Kill(const char *Name)
{
    DARankSession *S = Get_Or_Create_Session(Name);
    if (S) S->BuildingsDestroyed++;
}

void DARanksPlugin::Remove_Session(const StringClass &Name)
{
    for (int i = 0; i < m_Session.Count(); i++)
        if (m_Session[i].Name == Name)
        {
            m_Session.Delete(i);
            return;
        }
}

float DARanksPlugin::Get_Final_Session_Score(const DARankSession &Session) const
{
    for (SLNode<cPlayer> *N = Get_Player_List()->Head(); N; N = N->Next())
    {
        cPlayer *P = N->Data();
        if (!P) continue;
        StringClass PName;
        Get_Name_From_Player(P, PName);
        if (PName == Session.Name)
            return P->Get_Score();
    }
    return Session.ScoreSaved;
}

void DARanksPlugin::Debug_Rank_Point_Message(cPlayer *Player, const char *Format, ...) const
{
    if (!m_DebugRankPoints || !Player)
        return;

    char Message[256];
    va_list Args;
    va_start(Args, Format);
    _vsnprintf_s(Message, sizeof(Message), _TRUNCATE, Format, Args);
    va_end(Args);

    DA::Page_Player(Player,"%s", Message);
    DebugMsg("%s", Message);
}

float DARanksPlugin::Calculate_Rank_Points(const DARankSession &Session, float FinalScore) const
{
    float Points = (Session.BuildingsDestroyed       * m_MVPWeightBuilding)
                 + (Session.BuildingDamagePoints)
                 + (Session.VehicleKillRankPoints    * m_MVPWeightVehicle)
                 + (FinalScore                       * m_MVPWeightScore)
                 + (Session.KillRankPoints           * m_MVPWeightKill)
                 + (Session.BuildingRepairPoints     * m_MVPWeightBuildingRepair)
                 + (Session.VehicleRepairPoints      * m_MVPWeightVehicleRepair)
                 - (Session.DeathCostPoints          * m_MVPPenaltyDeath)
                 - (Session.VehicleLostCostPoints    * m_MVPPenaltyVehicleLost);

    return Points < 0.0f ? 0.0f : Points; // floor at 0 per game
}

void DARanksPlugin::Commit_Session(const DARankSession &Session,float FinalScore, float RankPoints,bool CountGame, bool AwardMVP)
{
    DARankRecord *R = Get_Or_Create(Session.Name.Peek_Buffer());
    R->TotalRankPoints += RankPoints;
    R->TotalScore  += FinalScore;
    R->TotalKills  += Session.Kills;
    R->TotalDeaths += Session.Deaths;
    if (CountGame)
    {
        R->Games++;
        if      (Session.Team == 0) R->GamesGDI++;
        else if (Session.Team == 1) R->GamesNod++;
    }
    if (AwardMVP) R->MVP++;

    for (int i = 0; i < Session.CharactersBought.Count(); i++)
        Add_Preset_Stat(R->CharactersBought,
                        Session.CharactersBought[i].Preset.Peek_Buffer(),
                        Session.CharactersBought[i].Count);
    for (int i = 0; i < Session.VehiclesBought.Count(); i++)
        Add_Preset_Stat(R->VehiclesBought,
                        Session.VehiclesBought[i].Preset.Peek_Buffer(),
                        Session.VehiclesBought[i].Count);
    for (int i = 0; i < Session.InfantryKilled.Count(); i++)
        Add_Preset_Stat(R->InfantryKilled,
                        Session.InfantryKilled[i].Preset.Peek_Buffer(),
                        Session.InfantryKilled[i].Count);
    for (int i = 0; i < Session.CharactersLost.Count(); i++)
        Add_Preset_Stat(R->CharactersLost,
                        Session.CharactersLost[i].Preset.Peek_Buffer(),
                        Session.CharactersLost[i].Count);
    for (int i = 0; i < Session.VehiclesKilled.Count(); i++)
        Add_Preset_Stat(R->VehiclesKilled,
                        Session.VehiclesKilled[i].Preset.Peek_Buffer(),
                        Session.VehiclesKilled[i].Count);
    for (int i = 0; i < Session.BuildingsKilled.Count(); i++)
        Add_Preset_Stat(R->BuildingsKilled,
                        Session.BuildingsKilled[i].Preset.Peek_Buffer(),
                        Session.BuildingsKilled[i].Count);
    for (int i = 0; i < Session.VehiclesLost.Count(); i++)
        Add_Preset_Stat(R->VehiclesLost,
                        Session.VehiclesLost[i].Preset.Peek_Buffer(),
                        Session.VehiclesLost[i].Count);
}

int DARanksPlugin::Get_Record_Rank(const DARankRecord *Record) const
{
    if (!Record) return 0;

    int Rank = 1;
    for (int i = 0; i < m_Records.Count(); i++)
        if (m_Records[i] != Record && m_Records[i]->TotalRankPoints > Record->TotalRankPoints)
            Rank++;
    return Rank;
}

int DARanksPlugin::Get_Global_Record_Rank(const DAGlobalRankRecord *Record) const
{
    if (!Record) return 0;
    if (Record->Rank > 0) return Record->Rank;

    int Rank = 1;
    for (int i = 0; i < m_GlobalRecords.Count(); i++)
        if (&m_GlobalRecords[i] != Record && m_GlobalRecords[i].RankPoints > Record->RankPoints)
            Rank++;
    return Rank;
}

DARankRecord *DARanksPlugin::Find_Record_By_Query(const char *Query) const
{
    if (!Query || !*Query) return NULL;

    DARankRecord *PrefixMatch = NULL;
    int PrefixMatches = 0;
    const int QueryLen = (int)strlen(Query);

    for (int i = 0; i < m_Records.Count(); i++)
    {
        const char *Name = m_Records[i]->Name.Peek_Buffer();
        if (_stricmp(Name, Query) == 0)
            return m_Records[i];

        if (_strnicmp(Name, Query, QueryLen) == 0)
        {
            PrefixMatch = m_Records[i];
            PrefixMatches++;
        }
    }

    return PrefixMatches == 1 ? PrefixMatch : NULL;
}

const DAGlobalRankRecord *DARanksPlugin::Find_Global_Record_By_Query(const char *Query) const
{
    if (!Query || !*Query) return NULL;

    const DAGlobalRankRecord *PrefixMatch = NULL;
    int PrefixMatches = 0;
    const int QueryLen = (int)strlen(Query);

    for (int i = 0; i < m_GlobalRecords.Count(); i++)
    {
        const char *Name = m_GlobalRecords[i].Name.Peek_Buffer();
        if (_stricmp(Name, Query) == 0)
            return &m_GlobalRecords[i];

        if (_strnicmp(Name, Query, QueryLen) == 0)
        {
            PrefixMatch = &m_GlobalRecords[i];
            PrefixMatches++;
        }
    }

    return PrefixMatches == 1 ? PrefixMatch : NULL;
}

void DARanksPlugin::Update_Player_Rank_Tag(cPlayer *Player)
{
    if (!Player) return;

    DAPlayerClass *DAPlayer = Player->Get_DA_Player();
    if (!DAPlayer) return;

    StringClass Name;
    Get_Name_From_Player(Player, Name);
    if (!Name.Get_Length()) return;

    DARankRecord *Record = NULL;
    for (int i = 0; i < m_Records.Count(); i++)
    {
        if (_stricmp(m_Records[i]->Name.Peek_Buffer(), Name.Peek_Buffer()) == 0)
        {
            Record = m_Records[i];
            break;
        }
    }

    const DAGlobalRankRecord *GlobalRecord = Find_Global_Record(Name.Peek_Buffer());
    int GlobalRank = GlobalRecord ? Get_Global_Record_Rank(GlobalRecord) : 0;
    int MonthlyRank = Record ? Get_Record_Rank(Record) : 0;

    char Tag[64];
    if (GlobalRank > 0 || MonthlyRank > 0)
        _snprintf_s(Tag, sizeof(Tag), _TRUNCATE, "Rank: Global: %d Month: %d", GlobalRank, MonthlyRank);
    else
        _snprintf_s(Tag, sizeof(Tag), _TRUNCATE, "Unranked");

    DAPlayer->Add_Tag(Tag, 100, DAPlayerFlags::LEGACYTAG);
}


bool DARanksPlugin::Should_Record_Stats() const
{
    return !m_EnableMinPlayers || The_Game()->Get_Current_Players() >= m_MinPlayers;
}


void DARanksPlugin::JSON_Escape(const char *In, char *Out, int MaxLen)
{
    int Pos = 0;
    // Reserve space for a potential two-character escape sequence plus the null terminator
    while (*In && Pos < MaxLen - 3)
    {
        if      (*In == '"')  { Out[Pos++] = '\\'; Out[Pos++] = '"';  }
        else if (*In == '\\') { Out[Pos++] = '\\'; Out[Pos++] = '\\'; }
        else if (*In == '\n') { Out[Pos++] = '\\'; Out[Pos++] = 'n';  }
        else if (*In == '\r') { Out[Pos++] = '\\'; Out[Pos++] = 'r';  }
        else                  { Out[Pos++] = *In; }
        In++;
    }
    Out[Pos] = '\0';
}

void DARanksPlugin::JSON_PresetArray(FILE *F, const char *Key,const DynamicVectorClass<DARankPresetStat> &V,const char *Indent, bool Last)
{
    fprintf(F, "%s\"%s\": {", Indent, Key);
    for (int i = 0; i < V.Count(); i++)
    {
        char Esc[256];
        JSON_Escape(V[i].Preset.Peek_Buffer(), Esc, sizeof(Esc));
        fprintf(F, "\"%s\": %d%s",
                Esc, V[i].Count, (i == V.Count() - 1) ? "" : ", ");
    }
    fprintf(F, "}%s\n", Last ? "" : ",");
}

void DARanksPlugin::JInt(FILE *F, const char *K, int V,const char *Ind, bool Last)
{
    fprintf(F, "%s\"%s\": %d%s\n", Ind, K, V, Last ? "" : ",");
}

void DARanksPlugin::JFloat(FILE *F, const char *K, float V,const char *Ind, bool Last)
{
    fprintf(F, "%s\"%s\": %.2f%s\n", Ind, K, V, Last ? "" : ",");
}

void DARanksPlugin::JString(FILE *F, const char *K, const char *V,const char *Ind, bool Last)
{
    char Esc[512];
    JSON_Escape(V, Esc, sizeof(Esc));
    fprintf(F, "%s\"%s\": \"%s\"%s\n", Ind, K, Esc, Last ? "" : ",");
}
