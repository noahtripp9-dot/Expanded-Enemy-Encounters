#pragma once
#include <array>
#include <limits>

namespace EEE {
enum class SpawnSlot { Primary, Secondary };
enum class RetryPolicy { Bounded, UntilTarget };
constexpr int MaxDensity = 4;
constexpr int MaxDifficulty = 10;
constexpr int MaxFieldResidents = 96;
constexpr int MaxFieldBosses = 5;

constexpr int DifficultyLevel(int level) {
    return level < 1 ? 1 : (level > MaxDifficulty ? MaxDifficulty : level);
}

// Major points use the approved curve; smaller footprints cap their population.
constexpr int MajorEncounterMembers(int level) {
    constexpr int curve[] = {2,3,4,5,6,8,10,12,14,16};
    return curve[DifficultyLevel(level)-1];
}
constexpr int EncounterMembers(int region, int level) {
    // Budget from authored usable footprint and template spacing, in game units squared.
    constexpr int area[]={1820000,1690000,1820000,2080000,2080000,1690000};
    constexpr int areaPerMember[]={113750,169000,113750,173333,173333,169000};
    const int cap=area[region]/areaPerMember[region];
    return MajorEncounterMembers(level) < cap ? MajorEncounterMembers(level) : cap;
}
constexpr int FieldEnemyTarget(int level) {
    int total=0;
    for(int region=0; region<6; ++region) total+=EncounterMembers(region,level);
    return total;
}

constexpr int FieldBossCount(int level) {
    return level < 4 ? 1 : (level < 6 ? 3 : 5);
}

enum class Role { Armed, Elite, Secondary, Heavy, Ranged, Swarm, Aquatic, Trap, Invisible, Special };

struct RosterEntry {
    const char* name;
    Role role;
};

// IDs follow the pinned roster and the existing Custom Presets save keys.
// Check the names before adopting any future upstream reorder.
constexpr RosterEntry Catalog[] = {
    {"Anubis", Role::Ranged},
    {"Armos", Role::Heavy},
    {"Arwing", Role::Special},
    {"Baby Dodongo", Role::Swarm},
    {"Bari", Role::Aquatic},
    {"Beamos", Role::Ranged},
    {"Big Skulltula", Role::Trap},
    {"Stalchild (Big)", Role::Heavy},
    {"Biri", Role::Aquatic},
    {"Iron Knuckle (Black)", Role::Elite},
    {"Blue Tektite", Role::Swarm},
    {"Bubble", Role::Special},
    {"Club Moblin", Role::Elite},
    {"Dark Link", Role::Elite},
    {"Dinolfos", Role::Armed},
    {"Dodongo", Role::Heavy},
    {"Fire Keese", Role::Swarm},
    {"Floor Tile", Role::Trap},
    {"Floormaster", Role::Trap},
    {"Flying Peahat", Role::Heavy},
    {"Flying Pot", Role::Trap},
    {"Freezard", Role::Ranged},
    {"Gerudo Fighter", Role::Armed},
    {"Gibdo", Role::Heavy},
    {"Gohma Larva", Role::Swarm},
    {"Guay", Role::Swarm},
    {"Ice Keese", Role::Swarm},
    {"Invisible Fire Keese", Role::Invisible},
    {"Invisible Floormaster", Role::Invisible},
    {"Invisible Ice Keese", Role::Invisible},
    {"Invisible Keese", Role::Invisible},
    {"Invisible Redead", Role::Invisible},
    {"Invisible Skulltula", Role::Invisible},
    {"Invisible Stalfos", Role::Invisible},
    {"Keese", Role::Swarm},
    {"Large Deku Baba", Role::Trap},
    {"Like-Like", Role::Trap},
    {"Lizalfos", Role::Armed},
    {"Mad Scrub", Role::Ranged},
    {"Wolfos (Normal)", Role::Secondary},
    {"Peahat Larva", Role::Swarm},
    {"Redead", Role::Heavy},
    {"Red Tektite", Role::Swarm},
    {"Shabom", Role::Aquatic},
    {"Shell Blade", Role::Aquatic},
    {"Skulltula", Role::Trap},
    {"Skull Kid", Role::Secondary},
    {"Small Deku Baba", Role::Trap},
    {"Stalchild (Small)", Role::Swarm},
    {"Spear Moblin", Role::Armed},
    {"Spike", Role::Aquatic},
    {"Stalfos", Role::Armed},
    {"Stinger", Role::Aquatic},
    {"Tailpasaran", Role::Aquatic},
    {"Torch Slug", Role::Swarm},
    {"Wallmaster", Role::Trap},
    {"Iron Knuckle (White)", Role::Elite},
    {"Wolfos (White)", Role::Secondary},
    {"Withered Deku Baba", Role::Trap},
};

enum class EncounterTemplate { Ambush, Bridge, Camp, Patrol, Road, Gate };
struct FieldSite {
    const char* territory;
    int x, y, z, yaw;
    int variant;
    int encounter = -1;
    int slot = 0;
};
struct EncounterDefinition {
    const char* name;
    EncounterTemplate layout;
    int x,y,z,yaw;
    int forwardX,forwardZ;
    int halfWidth,halfDepth; // Authored usable footprint, still checked against collision.
    int core,elite,support;
};
constexpr EncounterDefinition FieldEncounters[] = {
    {"Forest approach",EncounterTemplate::Ambush,3910,-158,7500,9728,803,596,700,650,51,49,46},
    {"Castle road",EncounterTemplate::Bridge,-250,0,1850,32767,0,-1000,650,650,51,9,16},
    {"Ranch perimeter",EncounterTemplate::Camp,260,225,6060,4096,383,924,700,650,51,56,48},
    {"Valley approach",EncounterTemplate::Patrol,-4640,-147,8460,-13056,-950,313,650,800,22,49,25},
    {"Lake road",EncounterTemplate::Road,-2440,-368,10460,0,0,1000,650,800,37,14,42},
    {"Kakariko approach",EncounterTemplate::Gate,2250,58,2560,8960,757,653,650,650,49,9,16},
};
constexpr FieldSite FormationSite(int region,int slot,int members=16) {
    const auto& e=FieldEncounters[region];
    // Complete paired ranks before adding support. The central approach remains open.
    const int side=slot%2==0 ? -1 : 1;
    const int rank=slot/2;
    int lateral=side*(180+(rank%2)*230);
    int longitudinal=(rank/2)*300-450;
    if(e.layout==EncounterTemplate::Patrol || e.layout==EncounterTemplate::Road) {
        lateral=side*(180+(rank%2)*100);longitudinal=rank*175-600;
    } else if(e.layout==EncounterTemplate::Ambush) {
        lateral=side*(330+(rank%2)*180);longitudinal=(rank/2)*300-450;
    } else if(e.layout==EncounterTemplate::Camp) {
        lateral=side*(220+(rank%2)*260);longitudinal=(rank/2)*300-450;
    }
    if(members%2==1 && slot==members-1) {lateral=0;longitudinal=-e.halfDepth;}
    const int variant=slot<8 ? (slot==6 || slot==7 ? e.elite : e.core) :
                      (slot<12 ? 16 : e.support);
    return {e.name,e.x+(e.forwardZ*lateral+e.forwardX*longitudinal)/1000,e.y,
            e.z+(-e.forwardX*lateral+e.forwardZ*longitudinal)/1000,e.yaw,variant,region,slot};
}
constexpr std::array<FieldSite,MaxFieldResidents> MakeResidents() {
    std::array<FieldSite,MaxFieldResidents> sites{};
    for(int i=0;i<MaxFieldResidents;++i) sites[i]=FormationSite(i%6,i/6);
    return sites;
}
constexpr auto Residents=MakeResidents();

// Authored routes around each point: a perimeter with approach spokes. Edges are
// ground/body checked at query time; jump/drop edges require the actor capability.
struct RouteNode { int x,y,z; };
constexpr int RouteNodesPerEncounter=12;
constexpr RouteNode RoutePoint(int region,int node) {
    const auto& e=FieldEncounters[region];
    constexpr int offsets[12][2]={{-650,-800},{0,-800},{650,-800},{650,0},
        {650,800},{0,800},{-650,800},{-650,0},{-1000,-1100},{1000,-1100},
        {1000,1100},{-1000,1100}};
    return {e.x+offsets[node][0],e.y,e.z+offsets[node][1]};
}
constexpr bool RouteEdge(int a,int b) {
    if(a<8 && b<8) return (a+1)%8==b || (b+1)%8==a;
    constexpr int links[8][2]={{0,8},{2,9},{4,10},{6,11},{8,9},{9,10},{10,11},{11,8}};
    for(const auto& link:links) if((link[0]==a && link[1]==b)||(link[0]==b && link[1]==a)) return true;
    return false;
}
enum class Traversal { Walk, Jump, Drop };
struct TraversalLink { int region; int x,z,toX,toZ; Traversal kind; };
// Candidate short links at the Ranch/Forest approaches. Runtime clearance and landing
// validation is mandatory; a rejected link remains unavailable to the route follower.
constexpr TraversalLink TraversalLinks[] = {
    {2,120,5950,120,6180,Traversal::Jump},
    {2,490,6060,720,6060,Traversal::Jump},
    {0,3820,7500,4050,7500,Traversal::Jump},
    {0,3910,7700,3910,7470,Traversal::Drop},
};
constexpr bool CanTraverse(int variant,Traversal kind) {
    return kind==Traversal::Walk || ((variant==51 || variant==33 || variant==37 || variant==14 ||
        variant==22 || variant==39 || variant==57) && (kind==Traversal::Jump || kind==Traversal::Drop));
}
// Bounded A*: callers supply collision/capability-filtered edge costs and an admissible heuristic.
template<int N,typename EdgeCost,typename Heuristic>
int RouteNext(int start,int goal,EdgeCost cost,Heuristic heuristic) {
    float distance[N]; int parent[N]; bool closed[N]{};
    for(int i=0;i<N;++i) {distance[i]=std::numeric_limits<float>::max();parent[i]=-1;}
    distance[start]=0;
    for(int step=0;step<N;++step) {
        int best=-1; float score=std::numeric_limits<float>::max();
        for(int i=0;i<N;++i) if(!closed[i] && distance[i]<std::numeric_limits<float>::max() &&
            distance[i]+heuristic(i,goal)<score) {best=i;score=distance[i]+heuristic(i,goal);}
        if(best<0) return -1;
        if(best==goal) {
            if(best==start) return goal;
            while(parent[best]!=start) {best=parent[best];if(best<0)return -1;}
            return best;
        }
        closed[best]=true;
        for(int j=0;j<N;++j) if(!closed[j]) {
            const float edge=cost(best,j);
            if(edge>=0 && distance[best]+edge<distance[j]) {
                distance[j]=distance[best]+edge;parent[j]=best;
            }
        }
    }
    return -1;
}

constexpr FieldSite Commanders[] = {
    {"East of Lon Lon Ranch", -850, 180, 5700, 0, 9}, // Iron Knuckle (Black)
    {"Northern plain", 1000, 1, 2200, 0, 56}, // Iron Knuckle (White)
    {"Western lowlands", -4300, -300, 1850, 0, 22}, // Gerudo Fighter
    {"Eastern hills", 2100, 390, 4700, 0, 12}, // Club Moblin
    {"Southern grasslands", -2100, -500, 11700, 0, 14}, // Dinolfos
};

static_assert(Residents.size() == MaxFieldResidents);
static_assert(sizeof(Commanders) / sizeof(FieldSite) == MaxFieldBosses);

constexpr int ActorCost(int variant) {
    return variant == 53 ? 8 : (variant == 18 || variant == 28 ? 3 : (variant == 0 ? 2 : 1));
}
constexpr bool UniqueVariant(int variant) { return variant == 2; }
constexpr int CustomIndex(int cursor, int member, int variants) {
    return variants > 0 ? (cursor + member) % variants : -1;
}

constexpr int CountAtDensity(bool enabled, int density, int locationCap) {
    if (!enabled || locationCap <= 0) {
        return 0;
    }
    const int level = density < 1 ? 1 : (density > MaxDensity ? MaxDensity : density);
    return level < locationCap ? level : locationCap;
}

// Visit budget counts successes, not surviving actors. Toggling the option or killing an
// enemy cannot refill it. Failed placement/spawns consume a separate bounded attempt budget.
class VisitBudget {
  public:
    static constexpr int MaxPerType = MaxDensity;
    static constexpr int MaxAttempts = 24;
    static constexpr int Delay = 90;
    static constexpr int RetryDelay = 25;

    void Reset() { *this = VisitBudget{}; }
    int Spawned() const { return primary + secondary; }
    int Spawned(SpawnSlot slot) const { return slot == SpawnSlot::Primary ? primary : secondary; }
    int Attempts() const { return attempts; }

    template <typename TrySpawn>
    void Tick(int requestedPrimary, int requestedSecondary, bool eligible, TrySpawn trySpawn,
              RetryPolicy retry = RetryPolicy::Bounded) {
        const bool wantsPrimary = primary < requestedPrimary && primary < MaxPerType;
        const bool wantsSecondary = secondary < requestedSecondary && secondary < MaxPerType;
        if (!eligible || (!wantsPrimary && !wantsSecondary) ||
            (retry == RetryPolicy::Bounded && attempts >= MaxAttempts)) {
            return;
        }
        if (wait > 0) {
            --wait;
            return;
        }
        const int attempt = attempts++;
        const bool chooseSecondary = wantsSecondary && (!wantsPrimary || attempt % 2 != 0);
        if (trySpawn(chooseSecondary ? SpawnSlot::Secondary : SpawnSlot::Primary, attempt)) {
            ++(chooseSecondary ? secondary : primary);
        }
        wait = RetryDelay;
    }

  private:
    int primary = 0;
    int secondary = 0;
    int attempts = 0;
    int wait = Delay;
};

class DungeonStalfos {
  public:
    void Defeat() { defeated = true; }
    void Unload() {
        if (!defeated) {
            budget.Reset();
        }
    }
    int Attempts() const { return budget.Attempts(); }

    template <typename TrySpawn>
    void Tick(TrySpawn trySpawn) {
        budget.Tick(1, 0, !defeated, trySpawn);
    }

  private:
    VisitBudget budget;
    bool defeated = false;
};
}
