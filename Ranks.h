#pragma once


#include "General.h"
#include "da_event.h"       // DAEventClass, DADamageType
#include "da_player.h"      // DAPlayerClass, DAPlayerFlags
#include "engine_vector.h"  // DynamicVectorClass
#include "engine_string.h"  // StringClass

class DamageableGameObj;
class ArmedGameObj;
class SoldierGameObj;
class SmartGameObj;
class cPlayer;

// ---------------------------------------------------------------------------
//  Damage contribution entry — one player's damage against one object
// ---------------------------------------------------------------------------
struct DARankDamageEntry
{
    StringClass Name;
    float       Damage;
    DARankDamageEntry() : Damage(0.0f) {}
    DARankDamageEntry(const char *N, float D) : Name(N), Damage(D) {}
    bool operator==(const DARankDamageEntry &O) const { return Name == O.Name; }
    bool operator!=(const DARankDamageEntry &O) const { return Name != O.Name; }
};

// ---------------------------------------------------------------------------
//  Per-object damage log — keyed by network ID
// ---------------------------------------------------------------------------
struct DARankObjectDamageLog
{
    int                                 NetworkID;
    DWORD                               LastDamageTick;
    DynamicVectorClass<DARankDamageEntry> Contributors;
    DARankObjectDamageLog() : NetworkID(0), LastDamageTick(0) {}
    explicit DARankObjectDamageLog(int ID) : NetworkID(ID), LastDamageTick(GetTickCount()) {}
    bool operator==(const DARankObjectDamageLog &O) const { return NetworkID == O.NetworkID; }
    bool operator!=(const DARankObjectDamageLog &O) const { return NetworkID != O.NetworkID; }
};

// ---------------------------------------------------------------------------
//  Tracks which player is currently on a paid character and what it cost
// ---------------------------------------------------------------------------
struct DARankPaidChar
{
    StringClass Name;
    float       Cost;
    DARankPaidChar() : Cost(0.0f) {}
    DARankPaidChar(const char *N, float C) : Name(N), Cost(C) {}
    bool operator==(const DARankPaidChar &O) const { return Name == O.Name; }
    bool operator!=(const DARankPaidChar &O) const { return Name != O.Name; }
};
struct DARankPresetStat
{
    StringClass Preset;
    int         Count;
    DARankPresetStat()                         : Count(0)       {}
    DARankPresetStat(const char *P, int C = 0) : Preset(P), Count(C) {}
    bool operator==(const DARankPresetStat &O) const { return Preset == O.Preset; }
    bool operator!=(const DARankPresetStat &O) const { return Preset != O.Preset; }
};

struct DAGlobalRankRecord
{
    StringClass Name;
    int         Rank;
    float       RankPoints;
    DAGlobalRankRecord() : Rank(0), RankPoints(0.0f) {}
    DAGlobalRankRecord(const char *N, float P = 0.0f, int R = 0) : Name(N), Rank(R), RankPoints(P) {}
    bool operator==(const DAGlobalRankRecord &O) const { return Name == O.Name; }
    bool operator!=(const DAGlobalRankRecord &O) const { return Name != O.Name; }
};

// ---------------------------------------------------------------------------
//  Full stats for one player
// ---------------------------------------------------------------------------
struct DARankRecord
{
    StringClass Name;

    float TotalRankPoints;
    int   TotalKills;
    int   TotalDeaths;
    float TotalKD;
    float TotalScore;
    int   MVP;
    int   Games;
    int   GamesGDI;
    int   GamesNod;


    // Preset breakdowns - whatever presets are seen get stored automatically
    DynamicVectorClass<DARankPresetStat> CharactersBought;  // character presets purchased
    DynamicVectorClass<DARankPresetStat> VehiclesBought;    // vehicle presets purchased
    DynamicVectorClass<DARankPresetStat> InfantryKilled;    // enemy character presets killed
    DynamicVectorClass<DARankPresetStat> CharactersLost;    // character presets died on
    DynamicVectorClass<DARankPresetStat> VehiclesKilled;    // enemy vehicle presets killed
    DynamicVectorClass<DARankPresetStat> BuildingsKilled;   // enemy building presets killed
    DynamicVectorClass<DARankPresetStat> VehiclesLost;      // vehicle preset you were in when destroyed


    DARankRecord()
        : TotalRankPoints(0.0f), TotalKills(0), TotalDeaths(0), TotalKD(0.0f),
          TotalScore(0.0f), MVP(0), Games(0), GamesGDI(0), GamesNod(0)
    {}
};

// ---------------------------------------------------------------------------
//  Per-game session entry (cleared on Game_Over_Event)
// ---------------------------------------------------------------------------
struct DARankSession
{
    StringClass Name;
    int         Team;
    int         Kills;
    int         Deaths;
    int         VehiclesDestroyed;
    int         BuildingsDestroyed;
    float       ScoreSaved;    // last known match score if the player is offline at game over
    float       KillRankPoints;         // accumulated kill points — raw cost of killed character, shared by damage dealt
    float       VehicleKillRankPoints;  // accumulated vehicle kill points — raw cost of killed vehicle, shared by damage dealt
    float       BuildingDamagePoints;   // direct building damage points, pre-weighted by infantry/vehicle rate
    float       BuildingRepairPoints;   // total repair done to friendly buildings (capped)
    float       VehicleRepairPoints;    // total repair done to friendly vehicles (capped)
    float       DeathCostPoints;        // accumulated death penalty — raw cost of character at time of death
    float       VehicleLostCostPoints;  // accumulated vehicle lost penalty — raw cost of vehicle at time of loss
    DWORD       JoinTick;               // GetTickCount() at session creation, for min game time check

    DynamicVectorClass<DARankPresetStat> CharactersBought;
    DynamicVectorClass<DARankPresetStat> VehiclesBought;
    DynamicVectorClass<DARankPresetStat> InfantryKilled;
    DynamicVectorClass<DARankPresetStat> CharactersLost;
    DynamicVectorClass<DARankPresetStat> VehiclesKilled;
    DynamicVectorClass<DARankPresetStat> BuildingsKilled;
    DynamicVectorClass<DARankPresetStat> VehiclesLost;

    DARankSession()                        : Team(-1), Kills(0), Deaths(0), VehiclesDestroyed(0), BuildingsDestroyed(0), ScoreSaved(0.0f), KillRankPoints(0.0f), VehicleKillRankPoints(0.0f), BuildingDamagePoints(0.0f), BuildingRepairPoints(0.0f), VehicleRepairPoints(0.0f), DeathCostPoints(0.0f), VehicleLostCostPoints(0.0f), JoinTick(GetTickCount()) {}
    DARankSession(const char *N, int T)    : Name(N), Team(T), Kills(0), Deaths(0), VehiclesDestroyed(0), BuildingsDestroyed(0), ScoreSaved(0.0f), KillRankPoints(0.0f), VehicleKillRankPoints(0.0f), BuildingDamagePoints(0.0f), BuildingRepairPoints(0.0f), VehicleRepairPoints(0.0f), DeathCostPoints(0.0f), VehicleLostCostPoints(0.0f), JoinTick(GetTickCount()) {}
    bool operator==(const DARankSession &O) const { return Name == O.Name; }
    bool operator!=(const DARankSession &O) const { return Name != O.Name; }
};

// =============================================================================
class DARanksPlugin : public DAEventClass
{
public:
    static DARanksPlugin *Instance;

    DARanksPlugin();
    ~DARanksPlugin();

    virtual void Settings_Loaded_Event();
    virtual void Level_Loaded_Event();
    virtual void Game_Over_Event();
    virtual void Player_Join_Event(cPlayer *Player);
    virtual void Player_Leave_Event(cPlayer *Player);

    virtual void Kill_Event(DamageableGameObj *Victim, ArmedGameObj *Killer,
                            float Damage, unsigned int Warhead,
                            float Scale, DADamageType::Type Type);

    virtual void Damage_Event(DamageableGameObj *Victim, ArmedGameObj *Damager,
                              float Damage, unsigned int Warhead,
                              float Scale, DADamageType::Type Type);

    virtual void Character_Purchase_Event(cPlayer *Player, float Cost,
                                          const SoldierGameObjDef *Item);
    virtual void Vehicle_Purchase_Event(cPlayer *Player, float Cost,
                                        const VehicleGameObjDef *Item);
    bool         Mini_Stats_Chat_Command(cPlayer *Player, const DATokenClass &Text,
                                         TextMessageEnum ChatType);
    bool         Main_Stats_Chat_Command(cPlayer *Player, const DATokenClass &Text,
                                         TextMessageEnum ChatType);
    bool         Top_Chat_Command(cPlayer *Player, const DATokenClass &Text,
                                  TextMessageEnum ChatType);

    DARankSession *Find_Session(const char *Name);
    DARankSession *Get_Or_Create_Session(const char *Name, int Team = -1);
    DARankRecord *Get_Or_Create(const char *Name);
    DARankRecord *Find_Record(const char *Name);

    void  Save_Stats();
    void  Load_Stats();
    void  Load_From_JSON();   // fallback if ranks.dat is missing
    void  Export_JSON();
    void  Reset_Monthly_Data();
    bool  Delete_Rank(const char *Name);
    bool  Ignore_Rank(const char *Name);
    bool  Unignore_Rank(const char *Name);
    bool  Merge_Ranks(const char *TargetName, const DynamicVectorClass<StringClass> &SourceNames);

private:
    DynamicVectorClass<DARankRecord*> m_Records;
    DynamicVectorClass<DARankSession> m_Session;
    DynamicVectorClass<DAGlobalRankRecord> m_GlobalRecords;
    DynamicVectorClass<StringClass> m_IgnoredPlayers;

    // Players currently on a purchased (cost > 0) character, with the cost stored
    DynamicVectorClass<DARankPaidChar> m_PaidCharPlayers;

    // Known vehicle preset costs (preset name -> last seen purchase price)
    DynamicVectorClass<DARankPaidChar> m_VehicleCosts;

    // Damage log — tracks per-player damage contributions per object this game
    DynamicVectorClass<DARankObjectDamageLog> m_DamageLog;


    // MVP score weights
    float m_MVPWeightBuilding;
    float m_MVPWeightVehicle;
    float m_MVPWeightScore;
    float m_MVPWeightKill;
    float m_MVPWeightBuildingRepair;  // rank points per unit of building repair
    float m_MVPWeightVehicleRepair;   // rank points per unit of vehicle repair

    // Penalty weights (subtracted from rank points per game, floored at 0)
    float m_MVPPenaltyDeath;          // penalty per paid character death — multiplied by raw character cost
    float m_MVPPenaltyVehicleLost;    // penalty per vehicle lost as driver — multiplied by raw vehicle cost

    // Building damage points (awarded in real time per HP damaged)
    float m_MVPWeightBuildingDamage;        // points per HP for infantry/C4
    float m_MVPWeightBuildingDamageVehicle; // points per HP for vehicle-sourced damage

    // Repair caps (max repair points counted per session)
    float m_RepairCapBuilding;
    float m_RepairCapVehicle;

    // Minimum seconds a player must be present for the session to count
    int   m_MinGameTime;
    bool  m_EnableMinPlayers;
    bool  m_SetTag;
    bool  m_ShowRankOnJoin;
    bool  m_DebugRankPoints;
    int   m_MinPlayers;
    DWORD m_LastDamageLogPurge;

    StringClass m_DataPath;
    StringClass m_JsonPath;
    StringClass m_GlobalRankPath;
    StringClass m_IgnorePath;

    static void        Add_Preset_Stat(DynamicVectorClass<DARankPresetStat> &V,const char *Preset, int Delta = 1);
    static void        Get_Name_From_Player(cPlayer *P, StringClass &Out);
    void               Load_Ignore_List();
    void               Save_Ignore_List() const;
    bool               Is_Ignored_Player(const char *Name) const;
    void               Log_Damage(int NetworkID, const char *PlayerName, float Damage);
    void               Purge_Expired_Damage_Logs();
    void               Clear_Damage_Log(int NetworkID);
    float              Get_Total_Damage(int NetworkID);
    void               Distribute_Kill_Points(int NetworkID, float TotalPoints, const char *KillerName, int KillerTeam, const char *Reason, const char *Preset);
    void               Session_Note_Kill(const char *Name);
    void               Session_Note_Vehicle_Kill(const char *Name);
    void               Session_Note_Building_Kill(const char *Name);
    void               Remove_Session(const StringClass &Name);
    float              Calculate_Rank_Points(const DARankSession &Session,float FinalScore) const;
    float              Get_Final_Session_Score(const DARankSession &Session) const;
    void               Debug_Rank_Point_Message(cPlayer *Player, const char *Format, ...) const;
    void               Commit_Session(const DARankSession &Session,
    float FinalScore, float RankPoints,
    bool CountGame,
    bool AwardMVP);
    int                Get_Record_Rank(const DARankRecord *Record) const;
    DARankRecord      *Find_Record_By_Query(const char *Query) const;
    DAGlobalRankRecord *Find_Global_Record(const char *Name);
    const DAGlobalRankRecord *Find_Global_Record(const char *Name) const;
    const DAGlobalRankRecord *Find_Global_Record_By_Query(const char *Query) const;
    DAGlobalRankRecord *Get_Or_Create_Global_Record(const char *Name);
    int                Get_Global_Record_Rank(const DAGlobalRankRecord *Record) const;
    void               Update_Player_Rank_Tag(cPlayer *Player);
    bool               Should_Record_Stats() const;
    void               Load_Global_Rank_Points();
    void               Save_Global_Rank_Points();
    void               Merge_Monthly_Into_Global();
    void               Remove_Zero_Point_Records();

    static void JSON_Escape(const char *In, char *Out, int MaxLen);
    static void JSON_PresetArray(FILE *F, const char *Key,
    const DynamicVectorClass<DARankPresetStat> &V,
    const char *Indent, bool Last);
    static void JInt   (FILE *F, const char *K, int V,const char *Ind, bool Last);
    static void JFloat (FILE *F, const char *K, float V, const char *Ind, bool Last);
    static void JString(FILE *F, const char *K, const char *V,const char *Ind, bool Last);
};

extern DARanksPlugin *DARanksPlugin_Instance;
