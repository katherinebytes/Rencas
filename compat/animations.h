/* Derived from locally installed Z.A.T.O. animation definitions. */
typedef struct { unsigned int asset; unsigned short ticks, fade; } AnimationFrame;
typedef struct { unsigned int id; unsigned short count, loop; const AnimationFrame *frames; } Animation;
static const AnimationFrame animation_0[]={{4234161769u,64,64},{2861546096u,64,64},{2819955043u,64,64},{2861546096u,64,64}};
static const AnimationFrame animation_1[]={{1590283174u,4,0},{3742429025u,4,0},{547810675u,4,0},{181196160u,4,0},{71212421u,4,0},{3742429025u,4,0},{123249234u,4,0},{3742429025u,4,0},{1231163455u,4,0}};
static const AnimationFrame animation_2[]={{3938980454u,13,0},{3279388723u,13,0},{2912774208u,13,0},{2419909701u,13,0},{2430369810u,13,0},{3538284031u,13,0}};
static const AnimationFrame animation_3[]={{3716355932u,13,0},{2151924212u,13,0},{1278384903u,13,0},{2505806702u,13,0},{2882866977u,13,0},{3660534856u,13,0}};
static const AnimationFrame animation_4[]={{2202844469u,13,0},{2556158044u,13,0},{2927995439u,13,0},{3674532374u,13,0},{3675101289u,13,0}};
static const AnimationFrame animation_5[]={{2084390495u,13,0},{1347641586u,13,0},{1720165413u,13,0},{1830149152u,13,0},{1825495187u,13,0},{3239236166u,13,0}};
static const AnimationFrame animation_6[]={{1363792821u,13,0},{1717106396u,13,0},{2088943791u,13,0},{2835480726u,13,0},{2836049641u,13,0},{1463433968u,13,0}};
static const AnimationFrame animation_7[]={{4242255713u,6,0},{725059464u,6,0},{725628379u,6,0},{667112538u,6,0},{2315125261u,6,0},{3552992820u,6,0},{2637876807u,6,0},{2310815894u,6,0},{2311384809u,6,0}};
static const AnimationFrame animation_8[]={{3200967896u,6,0},{2789825713u,6,0},{2841862526u,6,0},{1179537495u,6,0},{1723488196u,6,0},{454489693u,6,0},{3095534954u,6,0},{3733806067u,6,0},{3367191552u,6,0},{3367191552u,6,0}};
static const AnimationFrame animation_9[]={{1629282532u,26,64},{2630163978u,26,64},{4230793853u,26,64},{2366031441u,26,64},{3106762232u,26,64},{3059948299u,26,64}};
static const AnimationFrame animation_10[]={{1948553318u,13,0},{1288961587u,13,0},{922347072u,13,0},{429482565u,13,0},{439942674u,13,0},{429482565u,13,0},{922347072u,13,0}};
static const AnimationFrame animation_11[]={{1272901240u,128,0},{3528468081u,128,512}};
static const AnimationFrame animation_12[]={{3436813013u,19,0},{4214480892u,19,0},{4215152975u,19,0},{708299318u,19,0}};
static const Animation animations[]={{2138322953u,4,1,animation_0},{68714409u,9,1,animation_1},{1031052385u,6,1,animation_2},{83363512u,6,1,animation_3},{2017461200u,5,1,animation_4},{3341454714u,6,1,animation_5},{4291621115u,6,1,animation_6},{3876349150u,9,1,animation_7},{2299116946u,10,1,animation_8},{2552399746u,6,1,animation_9},{2710071576u,7,1,animation_10},{3749543785u,2,0,animation_11},{2605361889u,4,1,animation_12}};
static const char *const animation_names[]={"inejb","hands","crack","windo","ghost","tface","deface","ilooked","iss","mublur","ppulse","tosyacg","byebye"};
#define ANIMATION_COUNT (sizeof(animations)/sizeof(animations[0]))