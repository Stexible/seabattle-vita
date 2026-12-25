#include <SDL.h>
#include <SDL_ttf.h>
#include <psp2/touch.h>
#include "game.hpp"
#include "audio.hpp"
#include "storage.hpp"
#include "network.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {
// Vita ELF packaging appends SCE metadata behind LOAD segment 0. Keep a
// small, explicit read-only reserve so that metadata never collides with the
// next 64 KiB-aligned LOAD segment (vita-elf-create boundary condition).
[[gnu::used, gnu::section(".rodata.vita_padding"), gnu::aligned(16)]]
const unsigned char vitaElfPadding[32 * 1024] = {1};
constexpr int W=960,H=544;
constexpr SDL_Color PANEL{8,25,48,255}, CYAN{0,212,255,255}, TEXT{222,240,250,255}, MUTED{105,143,170,255};
struct LeaderboardEntry { std::string username; int wins=0, losses=0; };
struct App {
    bool running=true, battle=false, placing=false, placementHorizontal=true, confirmExit=false;
    int menuPage=0, volume=85, difficulty=1;
    int networkMode=0, roomKey=0;
    bool networkGame=false, networkReadySent=false, networkWaiting=false, networkHost=false, networkActionPending=false;
    bool pendingShot=false; int pendingShotRow=-1,pendingShotCol=-1; Uint32 pendingShotAt=0;
    std::string roomCode, roomCodeInput, networkStatus;
    std::unique_ptr<naval_net::SocketIoClient> socket;
    std::string accountName, authUsername, authPassword;
    int authMode=0, authFocus=0, authKey=0;
    bool authCaps=true, authSymbols=false;
    bool authenticated=false, serverOnline=false, localServerRunning=false;
    Uint32 nextStatusCheck=0, nextLeaderboardCheck=0, gameOverSplashUntil=0;
    bool gameOverSplashStarted=false, leaderboardLoading=false;
    std::string leaderboardError;
    int leaderboardPosition=0;
    std::vector<LeaderboardEntry> leaderboard;
    std::thread apiThread;
    std::mutex apiMutex;
    bool apiDone=false;
    int apiTask=0;
    naval_net::HttpResponse apiResponse;
    std::string apiError;
    bool apiTransportOk=false;
    int language=0;
    std::string offlineNickname="Игрок";
    std::string sessionCookie;
    bool leftShoulderHeld=false, rightShoulderHeld=false;
    int menu=0, row=7, col=7, boardSize=10, zoomField=0;
    float zoomBlend=0.0f, zoomFrom=0.0f, zoomTarget=0.0f;
    Uint32 zoomStarted=0, zoomReturnAt=0;
    Uint32 nextMove=0, nextAi=0;
    int moveDx=0, moveDy=0;
    bool moveRepeating=false, analogActive=false;
    int fxRow=-1, fxCol=-1; bool fxOnEnemy=false, fxHit=false, fxSunk=false; Uint32 fxStarted=0;
    int activeAirstrike=0, pendingAirstrike=0; bool placingMineMode=false; std::vector<naval::RadarCell> radarCells; Uint32 radarExpires=0;
    std::unique_ptr<naval::Match> match;
    std::string notice, battleLog;
};
TTF_Font *font=nullptr,*fontBold=nullptr;
std::map<std::string,SDL_Texture*> cache;
void color(SDL_Renderer*r,SDL_Color c){SDL_SetRenderDrawColor(r,c.r,c.g,c.b,c.a);}
void rect(SDL_Renderer*r,int x,int y,int w,int h,SDL_Color c){color(r,c);SDL_Rect q{x,y,w,h};SDL_RenderFillRect(r,&q);}
void line(SDL_Renderer*r,int x,int y,int xx,int yy,SDL_Color c){color(r,c);SDL_RenderDrawLine(r,x,y,xx,yy);}
void circle(SDL_Renderer*r,int x,int y,int radius,SDL_Color c){color(r,c);for(int dy=-radius;dy<=radius;++dy){int dx=static_cast<int>(std::sqrt(static_cast<float>(radius*radius-dy*dy)));SDL_RenderDrawLine(r,x-dx,y+dy,x+dx,y+dy);}}
void roundRect(SDL_Renderer*r,int x,int y,int w,int h,int rad,SDL_Color c){rect(r,x+rad,y,w-2*rad,h,c);rect(r,x,y+rad,rad,h-2*rad,c);rect(r,x+w-rad,y+rad,rad,h-2*rad,c);circle(r,x+rad,y+rad,rad,c);circle(r,x+w-rad-1,y+rad,rad,c);circle(r,x+rad,y+h-rad-1,rad,c);circle(r,x+w-rad-1,y+h-rad-1,rad,c);}
void outline(SDL_Renderer*r,int x,int y,int w,int h,SDL_Color c){color(r,c);SDL_Rect q{x,y,w,h};SDL_RenderDrawRect(r,&q);}
SDL_Texture* getText(SDL_Renderer*r,const std::string&s,bool bold,SDL_Color c){std::string k=s+(bold?"#b":"#r")+std::to_string(TTF_FontHeight(bold?fontBold:font))+"#"+std::to_string(c.r)+","+std::to_string(c.g)+","+std::to_string(c.b);auto it=cache.find(k);if(it!=cache.end())return it->second;SDL_Surface*sf=TTF_RenderUTF8_Blended(bold?fontBold:font,s.c_str(),c);if(!sf)return nullptr;SDL_Texture*t=SDL_CreateTextureFromSurface(r,sf);SDL_FreeSurface(sf);if(t)cache.emplace(k,t);return t;}
void text(SDL_Renderer*r,int x,int y,const std::string&s,int size,SDL_Color c,bool bold=false){TTF_Font*f=bold?fontBold:font;TTF_SetFontSize(f,size);SDL_Texture*t=getText(r,s,bold,c);if(!t)return;int w=0,h=0;SDL_QueryTexture(t,nullptr,nullptr,&w,&h);SDL_Rect d{x,y,w,h};SDL_RenderCopy(r,t,nullptr,&d);}
SDL_Texture* backgroundTexture=nullptr;
void drawBackgroundGeometry(SDL_Renderer*r){for(int y=0;y<H;y+=4){float k=static_cast<float>(y)/H;rect(r,0,y,W,4,{static_cast<Uint8>(3+2*k),static_cast<Uint8>(12+8*k),static_cast<Uint8>(27+19*k),255});}for(int i=0;i<8;++i)line(r,0,330+i*27,W,288+i*27,{8,39,63,100});circle(r,790,90,115,{4,24,47,255});circle(r,790,90,112,{5,19,39,255});circle(r,790,90,109,{4,17,35,255});for(int i=0;i<5;++i)line(r,0,4+i,W,4+i,{0,static_cast<Uint8>(90+i*8),static_cast<Uint8>(125+i*8),255});}
void createBackgroundTexture(SDL_Renderer*r){backgroundTexture=SDL_CreateTexture(r,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_TARGET,W,H);if(!backgroundTexture)return;SDL_SetTextureBlendMode(backgroundTexture,SDL_BLENDMODE_NONE);if(SDL_SetRenderTarget(r,backgroundTexture)!=0){SDL_DestroyTexture(backgroundTexture);backgroundTexture=nullptr;return;}drawBackgroundGeometry(r);SDL_SetRenderTarget(r,nullptr);}
void background(SDL_Renderer*r){if(backgroundTexture)SDL_RenderCopy(r,backgroundTexture,nullptr,nullptr);else drawBackgroundGeometry(r);}
void panel(SDL_Renderer*r,int x,int y,int w,int h){roundRect(r,x+2,y+5,w,h,13,{1,7,17,180});roundRect(r,x,y,w,h,13,PANEL);outline(r,x,y,w,h,{20,73,101,255});line(r,x+16,y+1,x+w-16,y+1,{26,110,139,255});}
void accent(SDL_Renderer*r,int x,int y,int w){roundRect(r,x,y,w,3,1,{0,118,157,255});roundRect(r,x,y,w/3,3,1,CYAN);}
void footer(SDL_Renderer*r,const char*l,const char*rr){rect(r,0,505,W,39,{2,8,19,255});line(r,0,505,W,505,{15,62,86,255});text(r,34,516,l,14,MUTED,true);SDL_Texture*t=getText(r,rr,true,{145,188,207,255});if(t){int w=0,h=0;SDL_QueryTexture(t,nullptr,nullptr,&w,&h);SDL_Rect d{W-28-w,516,w,h};SDL_RenderCopy(r,t,nullptr,&d);}}
void startMatch(App&a,int size){try{a.gameOverSplashStarted=false;a.gameOverSplashUntil=0;a.networkGame=false;a.networkReadySent=false;a.networkWaiting=false;a.menuPage=0;a.menu=0;a.zoomField=0;a.zoomBlend=0.0f;a.zoomFrom=0.0f;a.zoomTarget=0.0f;a.zoomStarted=SDL_GetTicks();a.activeAirstrike=0;a.radarCells.clear();a.radarExpires=0;a.match=std::make_unique<naval::Match>(size,true,a.difficulty);a.boardSize=size;a.row=size/2;a.col=size/2;a.battle=true;a.placing=true;a.placementHorizontal=true;a.notice.clear();a.battleLog="Расставьте флот";a.nextAi=0;}catch(const std::exception&e){a.notice=std::string("ОШИБКА СОЗДАНИЯ ИГРЫ: ")+e.what();a.battle=false;a.placing=false;}}
void drawCell(SDL_Renderer*r,int x,int y,int cell,int value,bool own,bool selected,bool reveal,bool fog=false,bool mine=false,bool crater=false,bool radar=false,bool radarShip=false);
void finishPlacement(App&a){
 if(!a.match||!a.match->playerPlacementComplete()||a.networkReadySent)return;
 a.placing=false;naval_audio::play(naval_audio::Sound::Sunk,-0.75f);
 if(a.networkGame){
  if(!a.socket||!a.socket->connected()){a.placing=true;a.notice="НЕТ СОЕДИНЕНИЯ С ИГРОВЫМ СЕРВЕРОМ";return;}
  const auto&board=a.match->playerBoard();std::string payload="{\"ships\":[";
  for(std::size_t i=0;i<board.ships.size();++i){const auto&ship=board.ships[i];if(i)payload+=",";
   payload+="{\"id\":\""+ship.id+"\",\"size\":"+std::to_string(ship.size)+",\"cells\":[";
   for(std::size_t j=0;j<ship.cells.size();++j){if(j)payload+=",";payload+="["+std::to_string(ship.cells[j].row)+","+std::to_string(ship.cells[j].col)+"]";}
   payload+="]}";
  }
  payload+="],\"fogCells\":[";std::size_t n=0;
  for(int key:board.fog){if(n++)payload+=",";payload+="\""+std::to_string(key/a.boardSize)+","+std::to_string(key%a.boardSize)+"\"";}
  payload+="]}";std::string error;
  if(!a.socket->emit("player_ready",payload,error)){a.placing=true;a.notice="НЕ УДАЛОСЬ ОТПРАВИТЬ РАССТАНОВКУ: "+error;return;}
  a.networkReadySent=true;a.networkWaiting=true;a.placing=true;a.match->networkSetTurn(false);
  a.notice="РАССТАНОВКА ОТПРАВЛЕНА (HTTP 200). ЖДЁМ ПОДТВЕРЖДЕНИЯ battle_start.";
 }else a.nextAi=SDL_GetTicks()+1000;
}
void drawPlacement(SDL_Renderer*r,const App&a){
 background(r);if(!a.match)return;const auto&m=*a.match;const int n=m.size(),cell=n==15?22:31,ox=(W-n*cell)/2,oy=125;
 text(r,32,18,n==15?"РАССТАНОВКА ФЛОТА  /  15 × 15":"РАССТАНОВКА ФЛОТА  /  10 × 10",22,TEXT,true);
 text(r,34,49,"РАЗМЕЩАЙТЕ КОРАБЛИ — НЕ КАСАЯСЬ ДРУГ ДРУГА",12,CYAN,true);
 panel(r,ox-28,oy-37,n*cell+56,n*cell+81);
 const auto&b=m.playerBoard();
 for(int c=0;c<n;++c)text(r,ox+c*cell+(cell>=24?8:5),oy-20,std::string(1,static_cast<char>('A'+c)),cell>=24?10:8,MUTED,true);
 for(int y=0;y<n;++y){text(r,ox-(n==15?15:19),oy+y*cell+(cell>=24?8:5),std::to_string(y+1),cell>=24?9:7,MUTED,true);for(int x=0;x<n;++x)drawCell(r,ox+x*cell,oy+y*cell,cell,b.cells[y][x],true,false,true,m.playerFog({y,x}));}
 const int ship=m.nextPlayerShipSize();bool valid=m.canPlacePlayerShip({a.row,a.col},a.placementHorizontal);
 if(ship>0){SDL_Color c=valid?SDL_Color{45,205,150,255}:SDL_Color{238,82,85,255};for(int i=0;i<ship;++i){int rr=a.row+(a.placementHorizontal?0:i),cc=a.col+(a.placementHorizontal?i:0);if(rr<0||cc<0||rr>=n||cc>=n)continue;rect(r,ox+cc*cell+2,oy+rr*cell+2,cell-4,cell-4,c);outline(r,ox+cc*cell+1,oy+rr*cell+1,cell-2,cell-2,{230,248,255,255});}}
 const int remaining=static_cast<int>(m.remainingPlayerShips());
 text(r,ox-10,oy+n*cell+9,"СЛЕДУЮЩИЙ КОРАБЛЬ: "+std::to_string(ship),13,TEXT,true);
 text(r,ox-10,oy+n*cell+27,"ОСТАЛОСЬ: "+std::to_string(remaining),12,{118,191,211,255},true);
 if(a.networkWaiting&&a.networkReadySent){
  roundRect(r,190,205,580,116,10,{3,20,37,248});outline(r,190,205,580,116,{0,180,214,255});
  text(r,225,224,"РАССТАНОВКА ОТПРАВЛЕНА",19,CYAN,true);
  text(r,225,258,"HTTP 200: запрос принят транспортом",13,TEXT,true);
  text(r,225,282,"ОЖИДАНИЕ СОБЫТИЯ battle_start...",13,{255,196,100,255},true);
  text(r,225,306,"КОД КОМНАТЫ: "+(a.roomCode.empty()?std::string("—"):a.roomCode),11,MUTED,true);
  footer(r,"СОЕДИНЕНИЕ АКТИВНО — ОЖИДАНИЕ СЕРВЕРА","○ — ПОКИНУТЬ КОМНАТУ");
 }else footer(r,"СТРЕЛКИ — ДВИЖЕНИЕ   × — ПОСТАВИТЬ   □ — ПОВОРОТ","△ — АВТОРАССТАНОВКА");
}
void drawAuth(SDL_Renderer*r,const App&a){
 background(r);
 text(r,58,28,a.authMode==2?"УЧЁТНАЯ ЗАПИСЬ":"ИНТЕРНЕТ-АККАУНТ",27,TEXT,true);
 text(r,60,66,a.authMode==2?"SEA BATTLE":(a.authMode==0?"ВОЙТИ В АККАУНТ":"СОЗДАТЬ АККАУНТ"),13,CYAN,true);
 panel(r,45,105,500,340); panel(r,570,105,345,340);
 if(a.authMode==2){
  text(r,600,145,"ВЫ ВОШЛИ КАК",12,MUTED,true);
  text(r,600,178,a.accountName,25,TEXT,true);
  text(r,600,245,"СЕССИЯ СОХРАНЯЕТСЯ",13,CYAN,true);
  text(r,600,273,"И НЕ ТРЕБУЕТ ПОВТОРНОГО ВХОДА",11,MUTED,true);
  roundRect(r,600,340,280,48,8,{8,65,88,255}); outline(r,600,340,280,48,CYAN);
  text(r,630,354,"□  ВЫЙТИ ИЗ АККАУНТА",14,TEXT,true);
  footer(r,"□ — ВЫЙТИ","○ — НАЗАД"); return;
 }
 text(r,70,125,"КЛАВИАТУРА VITA",12,CYAN,true);
  const std::array<std::string,4> letters{"1234567890","QWERTYUIOP","ASDFGHJKL_","ZXCVBNM-"};
  const std::array<std::string,4> symbols{"!@#$%^&*()","[]{}?/|~<>", ".,:;=+_-()", "!?%$&^*@"};
  const auto&rows=a.authSymbols?symbols:letters;
 for(int row=0;row<4;++row)for(int col=0;col<10;++col){
  const int idx=row*10+col,x=65+col*46,y=160+row*58;
  std::string key=col<static_cast<int>(rows[row].size())?std::string(1,rows[row][col]):(idx==38?"DEL":"CLR");
  const bool selected=idx==a.authKey;
  roundRect(r,x,y,40,48,5,selected?SDL_Color{8,88,116,255}:SDL_Color{6,29,49,255});
  outline(r,x,y,40,48,selected?CYAN:SDL_Color{24,75,99,255});
  if(!a.authSymbols&&!a.authCaps&&key.size()==1&&key[0]>='A'&&key[0]<='Z')key[0]=static_cast<char>(key[0]-'A'+'a');
  text(r,x+7,y+13,key,selected?16:14,selected?TEXT:SDL_Color{155,190,207,255},true);
 }
 text(r,595,130,"РЕЖИМ  (L / R)",11,MUTED,true);
 text(r,595,154,a.authMode==0?"ВОЙТИ":"РЕГИСТРАЦИЯ",17,CYAN,true);
 text(r,595,195,"ЛОГИН",10,MUTED,true);
 roundRect(r,595,214,295,39,6,a.authFocus==0?SDL_Color{10,55,75,255}:SDL_Color{5,22,40,255});
 outline(r,595,214,295,39,a.authFocus==0?CYAN:SDL_Color{24,75,99,255});
 text(r,607,224,a.authUsername.empty()?"Введите логин":a.authUsername,14,a.authUsername.empty()?MUTED:TEXT,true);
 text(r,595,270,"ПАРОЛЬ",10,MUTED,true);
 roundRect(r,595,289,295,39,6,a.authFocus==1?SDL_Color{10,55,75,255}:SDL_Color{5,22,40,255});
 outline(r,595,289,295,39,a.authFocus==1?CYAN:SDL_Color{24,75,99,255});
 text(r,607,299,a.authPassword.empty()?"Введите пароль":std::string(a.authPassword.size(),'*'),14,a.authPassword.empty()?MUTED:TEXT,true);
 roundRect(r,595,355,295,42,7,{8,65,88,255}); outline(r,595,355,295,42,CYAN);
 text(r,625,367,a.authMode==0?"□  ВОЙТИ":"□  СОЗДАТЬ АККАУНТ",14,TEXT,true);
 if(!a.notice.empty())text(r,595,414,a.notice,10,{255,150,115,255},true);
 const std::string authFooter=std::string("SELECT — РЕГИСТР (")+(a.authCaps?"А-Я":"а-я")+")   START — СИМВОЛЫ   L/R — РЕЖИМ";
 footer(r,"↑↓←→ — КЛАВИШИ   × — ВВОД   △ — ПОЛЕ",authFooter.c_str());
}
void drawRoomCode(SDL_Renderer*r,const App&a);
void drawNetworkLobby(SDL_Renderer*r,const App&a);
void drawLeaderboard(SDL_Renderer*r,const App&a);
void menu(SDL_Renderer*r,const App&a){
 if(a.menuPage==8){drawLeaderboard(r,a);return;}
 if(a.menuPage==4){drawAuth(r,a);return;}
 if(a.menuPage==6){drawRoomCode(r,a);return;}
 if(a.menuPage==7){drawNetworkLobby(r,a);return;}
 background(r);text(r,58,42,"МОРСКОЙ БОЙ",37,TEXT,true);text(r,61,87,"МОРСКОЙ БОЙ  /  ВЕРСИЯ ДЛЯ VITA",13,{66,190,216,255},true);accent(r,60,119,340);
  const std::array<std::string,4> mainNames{"ПРОТИВ ИИ","МУЛЬТИПЛЕЕР","НАСТРОЙКИ","ВЫХОД"};
  const std::array<std::string,5> onlineMainNames{"ПРОТИВ ИИ","МУЛЬТИПЛЕЕР","НАСТРОЙКИ","ЛИДЕРЫ","ВЫХОД"};
 const std::array<std::string,4> aiNames{"СЛОЖНОСТЬ: "+std::string(a.difficulty==0?"ЮНГА":(a.difficulty==1?"КАПИТАН":"АДМИРАЛ")),"КЛАССИЧЕСКИЙ 10 × 10","РАСШИРЕННЫЙ 15 × 15","НАЗАД"};
 const std::array<std::string,3> multiNames{"ИНТЕРНЕТ","ЛОКАЛЬНАЯ ИГРА","НАЗАД"};
 const std::array<std::string,4> networkNames{"РЕЖИМ: "+std::string(a.networkMode==0?"КЛАССИКА 10×10":"РАСШИРЕННЫЙ 15×15"),"СОЗДАТЬ КОМНАТУ","ПОДКЛЮЧИТЬСЯ ПО КОДУ","НАЗАД"};
 const std::array<std::string,3> settingsNames{"ГРОМКОСТЬ","ЯЗЫК","НАЗАД"};
 const std::array<std::string,3> authNames{"ВОЙТИ","РЕГИСТРАЦИЯ","НАЗАД"};
 const std::string* names=nullptr;int count=0;const char* heading="ГЛАВНОЕ МЕНЮ";
 if(a.menuPage==0){const bool showLeaders=a.authenticated&&a.serverOnline;names=showLeaders?onlineMainNames.data():mainNames.data();count=showLeaders?5:4;}
 else if(a.menuPage==1){names=aiNames.data();count=4;heading="ПРОТИВ ИИ";}
 else if(a.menuPage==2){names=multiNames.data();count=3;heading="МУЛЬТИПЛЕЕР";}
 else if(a.menuPage==3){names=settingsNames.data();count=3;heading="НАСТРОЙКИ";}
 else if(a.menuPage==5){names=networkNames.data();count=4;heading="ИНТЕРНЕТ-МУЛЬТИПЛЕЕР";}
 else {names=authNames.data();count=3;heading="ТРЕБУЕТСЯ АВТОРИЗАЦИЯ";}
 text(r,61,count==5?130:151,heading,14,MUTED,true);
 for(int i=0;i<count;++i){int y=count==5?166+i*60:183+i*72;bool sel=i==a.menu;roundRect(r,57,y,440,59,9,sel?SDL_Color{8,65,88,255}:SDL_Color{6,24,44,255});outline(r,57,y,440,59,sel?SDL_Color{0,180,214,255}:SDL_Color{17,53,76,255});if(sel){roundRect(r,57,y,5,59,2,CYAN);circle(r,88,y+29,5,CYAN);}else circle(r,88,y+29,4,{41,91,115,255});text(r,110,y+17,names[i],16,sel?TEXT:SDL_Color{150,181,198,255},true);if(a.menuPage==3&&i==0){roundRect(r,260,y+23,160,12,5,{5,18,32,255});roundRect(r,260,y+23,160*a.volume/100,12,5,CYAN);circle(r,260+160*a.volume/100,y+29,8,TEXT);text(r,430,y+19,std::to_string(a.volume)+"%",12,CYAN,true);}else if(a.menuPage==3&&i==1)text(r,300,y+18,"РУССКИЙ",13,CYAN,true);else text(r,458,y+19,"0"+std::to_string(i+1),12,sel?CYAN:MUTED,true);}
 panel(r,548,155,354,282);text(r,578,184,a.menuPage==4?"ДОСТУП К МУЛЬТИПЛЕЕРУ":"СОСТОЯНИЕ ИГРОКА",14,{80,190,214,255},true);text(r,578,216,a.menuPage==4?"ВОЙДИТЕ В АККАУНТ":"ГОТОВ К БОЮ",20,TEXT,true);accent(r,578,250,294);
 text(r,578,268,"АККАУНТ",10,MUTED,true);text(r,660,266,a.authenticated?"АВТОРИЗОВАН":"ГОСТЬ  /  НЕ ВОЙДЕН",12,TEXT,true);
 if(a.menuPage==4){text(r,578,299,"ВХОД В ИНТЕРНЕТ-ПРОФИЛЬ",11,TEXT,true);text(r,578,322,"НИКНЕЙМ И ПАРОЛЬ SEA BATTLE",10,MUTED,true);text(r,578,344,"ЛОКАЛЬНАЯ ИГРА ДОСТУПНА БЕЗ ВХОДА",9,MUTED,true);text(r,578,371,"ОФЛАЙН-ПРОФИЛЬ НЕ ЗАВИСИТ ОТ АККАУНТА",9,{94,205,220,255},true);}
 else {circle(r,585,304,5,a.serverOnline?SDL_Color{55,210,145,255}:SDL_Color{235,75,75,255});text(r,600,296,a.serverOnline?"ИНТЕРНЕТ-СЕРВЕР: СОЕДИНЕНИЕ ЕСТЬ":"ИНТЕРНЕТ-СЕРВЕР: НЕТ СВЯЗИ",10,TEXT,true);circle(r,585,332,5,a.localServerRunning?SDL_Color{55,210,145,255}:SDL_Color{235,75,75,255});text(r,600,324,a.localServerRunning?"ЛОКАЛЬНЫЙ СЕРВЕР: ЗАПУЩЕН":"ЛОКАЛЬНЫЙ СЕРВЕР: НЕ ЗАПУЩЕН",10,TEXT,true);text(r,578,354,"ПОЗИЦИЯ В ЛИДЕРБОРДЕ",10,MUTED,true);text(r,790,351,a.authenticated&&a.serverOnline&&a.leaderboardPosition>0?"#"+std::to_string(a.leaderboardPosition):"—",15,TEXT,true);roundRect(r,578,380,294,34,6,{7,51,69,255});text(r,590,389,a.authenticated?"СЕССИЯ АКТИВНА":"НУЖЕН ВХОД В АККАУНТ",10,a.authenticated?CYAN:SDL_Color{255,196,100,255},true);}
 if(!a.notice.empty())text(r,58,475,a.notice,11,{255,150,115,255},true);
 footer(r,a.menuPage==3?"← / →  ИЗМЕНИТЬ   ×  ВЫБРАТЬ":"↑ / ↓  ВЫБОР   ×  ПОДТВЕРДИТЬ",a.menuPage==0?"○  ВЫХОД":"○  НАЗАД");
}
void drawRoomCode(SDL_Renderer*r,const App&a){
 background(r);text(r,58,38,"ПОДКЛЮЧЕНИЕ К КОМНАТЕ",27,TEXT,true);
 panel(r,120,105,720,330);
 text(r,160,135,"ВВЕДИТЕ ШЕСТИЗНАЧНЫЙ КОД",15,CYAN,true);
 roundRect(r,160,170,640,54,8,{4,18,34,255});outline(r,160,170,640,54,CYAN);
 std::string shown=a.roomCodeInput;while(shown.size()<6)shown+="_";
 text(r,190,180,shown,28,TEXT,true);
 for(int i=0;i<16;++i){int x=175+(i%8)*78,y=250+(i/8)*68;std::string key(1,i<10?static_cast<char>('0'+i):static_cast<char>('A'+i-10));bool sel=i==a.roomKey;roundRect(r,x,y,62,48,6,sel?SDL_Color{8,88,116,255}:SDL_Color{6,29,49,255});outline(r,x,y,62,48,sel?CYAN:SDL_Color{24,75,99,255});text(r,x+20,y+11,key,18,TEXT,true);}
 roundRect(r,175,380,120,34,6,{7,48,67,255});outline(r,175,380,120,34,{24,110,140,255});text(r,200,388,"DEL",13,TEXT,true);
 roundRect(r,310,380,150,34,6,{7,48,67,255});outline(r,310,380,150,34,{24,110,140,255});text(r,330,388,"ОЧИСТИТЬ",12,TEXT,true);
 roundRect(r,620,380,180,34,6,{8,65,88,255});outline(r,620,380,180,34,CYAN);text(r,645,388,"ПОДКЛЮЧИТЬ",12,TEXT,true);
 if(!a.notice.empty())text(r,475,390,a.notice,9,{255,150,115,255},true);
 footer(r,"СТРЕЛКИ — ВЫБОР   × — ДОБАВИТЬ   △ — УДАЛИТЬ","□ — ПОДКЛЮЧИТЬ   ○ — НАЗАД");
}
void drawNetworkLobby(SDL_Renderer*r,const App&a){
 background(r);text(r,58,38,"ИНТЕРНЕТ-КОМНАТА",27,TEXT,true);
 panel(r,130,115,700,300);
 text(r,180,155,"КОД ДЛЯ СОПЕРНИКА",14,MUTED,true);
 text(r,180,195,a.roomCode,48,CYAN,true);
 text(r,180,285,a.networkStatus.empty()?"ОЖИДАНИЕ ПОДКЛЮЧЕНИЯ...":a.networkStatus,17,TEXT,true);
 text(r,180,335,a.networkMode==0?"КЛАССИКА 10 × 10":"РАСШИРЕННЫЙ РЕЖИМ 15 × 15",13,MUTED,true);
 if(!a.notice.empty())text(r,180,375,a.notice,11,{255,150,115,255},true);
 footer(r,"ПЕРЕДАЙТЕ КОД ДРУГОМУ ИГРОКУ","○ — ОТМЕНА");
}
void drawLeaderboard(SDL_Renderer*r,const App&a){
 background(r);text(r,58,35,"ЛИДЕРБОРД",28,TEXT,true);text(r,60,72,"ОБЩИЙ РЕЙТИНГ SEA BATTLE",12,CYAN,true);
 panel(r,80,112,800,345);
 text(r,112,132,"МЕСТО",11,MUTED,true);text(r,205,132,"ИГРОК",11,MUTED,true);text(r,590,132,"ПОБЕДЫ",11,MUTED,true);text(r,710,132,"ПОРАЖЕНИЯ",11,MUTED,true);
 for(int i=0;i<7&&i<static_cast<int>(a.leaderboard.size());++i){const auto&e=a.leaderboard[i];int y=160+i*34;const bool self=e.username==a.accountName;
  if(self)roundRect(r,104,y-3,730,29,5,{7,63,83,255});
  text(r,120,y,std::to_string(i+1),13,self?CYAN:TEXT,true);text(r,205,y,e.username,13,self?CYAN:TEXT,true);
  text(r,610,y,std::to_string(e.wins),13,TEXT,true);text(r,735,y,std::to_string(e.losses),13,TEXT,true);
 }
 if(a.leaderboardLoading)text(r,112,420,"ЗАГРУЗКА РЕЙТИНГА...",13,CYAN,true);
 else if(!a.leaderboardError.empty())text(r,112,420,a.leaderboardError,10,{255,150,115,255},true);
 else if(a.leaderboard.empty())text(r,112,420,"ПОКА НЕТ РЕЗУЛЬТАТОВ",12,MUTED,true);
 text(r,112,440,a.leaderboardPosition>0?"ВАША ПОЗИЦИЯ: #"+std::to_string(a.leaderboardPosition):"ВАША ПОЗИЦИЯ: НЕТ В РЕЙТИНГЕ",11,CYAN,true);
 footer(r,"× — ОБНОВИТЬ РЕЙТИНГ","○ — НАЗАД");
}
void menuMove(App&a,int delta){int count=a.menuPage==0?((a.authenticated&&a.serverOnline)?5:4):(a.menuPage==1?4:(a.menuPage==5?4:3));a.menu=(a.menu+delta+count)%count;}
void menuBack(App&a){
 if(a.menuPage==0){a.running=false;return;}
 if(a.menuPage==8){a.menuPage=0;a.menu=0;a.notice.clear();return;}
 if(a.menuPage==7||a.menuPage==6){if(a.socket){std::string error;a.socket->emit("leave_room","{}",error);a.socket->disconnect();a.socket.reset();}a.networkGame=false;a.menuPage=5;a.menu=1;a.notice.clear();return;}
 int parent=a.menuPage==1?0:(a.menuPage==2?1:(a.menuPage==4?2:(a.menuPage==5?2:2)));
 a.menuPage=0;a.menu=parent;a.notice.clear();
}
void savePersistentState(const App&a){
 naval_storage::Settings settings;
 settings.volume=a.volume;
 settings.language=a.language;
 settings.offlineNickname=a.offlineNickname;
 settings.sessionCookie=a.sessionCookie;
 naval_storage::save(settings);
}
std::string jsonStringField(const std::string&body,const std::string&key){
 const std::string token="\"" + key + "\":\"";
 auto pos=body.find(token); if(pos==std::string::npos)return {};
 pos+=token.size(); const auto end=body.find('"',pos);
 return end==std::string::npos?std::string{}:body.substr(pos,end-pos);
}
int jsonIntField(const std::string&json,const std::string&key,int fallback=0){
 const std::string token="\""+key+"\":";auto p=json.find(token);if(p==std::string::npos)return fallback;
 p+=token.size();while(p<json.size()&&json[p]==' ')++p;
 return std::atoi(json.c_str()+p);
}
bool jsonBoolField(const std::string&json,const std::string&key,bool fallback=false){
 const std::string token="\""+key+"\":";auto p=json.find(token);if(p==std::string::npos)return fallback;
 p+=token.size();return json.compare(p,4,"true")==0;
}
std::vector<std::string> jsonObjectArray(const std::string&json,const std::string&key){
 std::vector<std::string>out;const std::string token="\""+key+"\":[";auto p=json.find(token);
 if(p==std::string::npos)return out;p+=token.size();int depth=0;bool quoted=false,escaped=false;std::size_t begin=0;
 for(;p<json.size();++p){char c=json[p];if(quoted){if(escaped)escaped=false;else if(c=='\\')escaped=true;else if(c=='"')quoted=false;continue;}
  if(c=='"'){quoted=true;continue;}if(c=='{'){if(depth++==0)begin=p;}else if(c=='}'&&depth>0){if(--depth==0)out.push_back(json.substr(begin,p-begin+1));}
  else if(c==']'&&depth==0)break;
 }return out;
}
std::vector<std::string> jsonStringArray(const std::string&json,const std::string&key){
 std::vector<std::string>out;const std::string token="\""+key+"\":[";auto p=json.find(token);if(p==std::string::npos)return out;p+=token.size();
 while(p<json.size()&&json[p]!=']'){if(json[p]=='"'){++p;std::string v;bool esc=false;for(;p<json.size();++p){char c=json[p];if(esc){v.push_back(c);esc=false;}else if(c=='\\')esc=true;else if(c=='"'){++p;break;}else v.push_back(c);}out.push_back(v);}else ++p;}return out;
}
std::vector<std::string> jsonTopObjectArray(const std::string&json){
 std::vector<std::string>out;int depth=0;bool quoted=false,escaped=false;std::size_t begin=0;
 for(std::size_t p=0;p<json.size();++p){char c=json[p];if(quoted){if(escaped)escaped=false;else if(c=='\\')escaped=true;else if(c=='"')quoted=false;continue;}
  if(c=='"'){quoted=true;continue;}if(c=='{'){if(depth++==0)begin=p;}else if(c=='}'&&depth>0){if(--depth==0)out.push_back(json.substr(begin,p-begin+1));}
 }return out;
}
std::vector<naval::Cell> jsonCellPairs(const std::string&json,const std::string&key){
 std::vector<naval::Cell>out;const std::string token="\""+key+"\":[";auto p=json.find(token);if(p==std::string::npos)return out;p+=token.size();
 while(p<json.size()&&json[p]!=']'){if(json[p]=='['){++p;while(p<json.size()&&(json[p]==' '||json[p]==','))++p;char*end=nullptr;int r=std::strtol(json.c_str()+p,&end,10);if(end==json.c_str()+p)break;p=static_cast<std::size_t>(end-json.c_str());while(p<json.size()&&(json[p]==' '||json[p]==','))++p;int c=std::strtol(json.c_str()+p,&end,10);if(end==json.c_str()+p)break;p=static_cast<std::size_t>(end-json.c_str());while(p<json.size()&&json[p]!=']')++p;if(p<json.size())++p;out.push_back({r,c});}else ++p;}return out;
}
void startApiRequest(App&a,int task){
 if(a.apiThread.joinable()||a.apiTask!=0)return;
 if(task==2&&(!a.serverOnline||!a.authenticated)){a.leaderboardError="ТРЕБУЕТСЯ СОЕДИНЕНИЕ И АВТОРИЗАЦИЯ";return;}
 a.apiTask=task;a.apiDone=false;a.apiError.clear();a.apiResponse={};a.apiTransportOk=false;
 if(task==2){a.leaderboardLoading=true;a.leaderboardError.clear();a.nextLeaderboardCheck=SDL_GetTicks()+300000;}else a.nextStatusCheck=SDL_GetTicks()+30000;
 const std::string cookie=a.sessionCookie;
 a.apiThread=std::thread([&a,cookie,task]{
  naval_net::HttpResponse response;std::string error;bool ok=naval_net::initialize(error);
  if(ok)ok=naval_net::request("GET",task==1?"/api/auth/me":"/api/scores/leaderboard?category=all","",cookie,response,error);
  std::lock_guard<std::mutex>lock(a.apiMutex);a.apiResponse=std::move(response);a.apiError=std::move(error);a.apiTransportOk=ok;a.apiDone=true;
 });
}
void refreshLeaderboard(App&a){startApiRequest(a,2);}
void processApiResult(App&a){
 if(a.apiTask==0)return;
 {std::lock_guard<std::mutex>lock(a.apiMutex);if(!a.apiDone)return;}
 if(a.apiThread.joinable())a.apiThread.join();
 naval_net::HttpResponse response;std::string error;bool ok=false;int task=a.apiTask;
 {std::lock_guard<std::mutex>lock(a.apiMutex);response=std::move(a.apiResponse);error=std::move(a.apiError);ok=a.apiTransportOk;a.apiDone=false;}
 a.apiTask=0;
 if(task==1){
  if(!ok){a.serverOnline=false;a.authenticated=false;}
  else{a.serverOnline=response.status>0;
   if(response.status==200){a.authenticated=true;a.accountName=jsonStringField(response.body,"username");if(!response.sessionCookie.empty())a.sessionCookie=response.sessionCookie;}
   else if(response.status==401||response.status==403){a.authenticated=false;a.accountName.clear();a.sessionCookie.clear();a.leaderboard.clear();a.leaderboardPosition=0;a.nextLeaderboardCheck=0;savePersistentState(a);}
   else if(response.status>=500)a.authenticated=false;
  }
 }else if(task==2){
  if(!ok||response.status!=200)a.leaderboardError=error.empty()?"ОШИБКА СЕРВЕРА: "+std::to_string(response.status):error;
  else{a.leaderboard.clear();a.leaderboardPosition=0;
   for(const auto&item:jsonTopObjectArray(response.body)){LeaderboardEntry e;e.username=jsonStringField(item,"username");e.wins=jsonIntField(item,"wins");e.losses=jsonIntField(item,"losses");if(!e.username.empty()){a.leaderboard.push_back(e);if(e.username==a.accountName)a.leaderboardPosition=static_cast<int>(a.leaderboard.size());}}
   a.leaderboardError.clear();
  }a.leaderboardLoading=false;
 }
}
void startNetworkSetup(App&a,int size){
 try{
  a.menuPage=0;a.menu=0;a.match=std::make_unique<naval::Match>(size,true,a.difficulty);
  a.boardSize=size;a.row=size/2;a.col=size/2;a.battle=true;a.placing=true;
  a.placementHorizontal=true;a.zoomField=0;a.zoomBlend=0;a.zoomFrom=0;a.zoomTarget=0;
  a.activeAirstrike=0;a.placingMineMode=false;a.radarCells.clear();a.radarExpires=0;
  a.networkWaiting=false;a.networkReadySent=false;a.gameOverSplashStarted=false;a.gameOverSplashUntil=0;a.notice.clear();a.battleLog="Расставьте флот";
 }catch(const std::exception&e){a.notice=std::string("ОШИБКА СОЗДАНИЯ СЕТЕВОЙ ИГРЫ: ")+e.what();}
}
void setZoom(App&a,int field);
void processNetworkEvents(App&a){
 if(!a.socket)return;
 for(const auto&e:a.socket->takeEvents()){
  const std::string&j=e.payload;
  if(e.name=="room_created"){
   a.roomCode=jsonStringField(j,"code");a.networkStatus="ОЖИДАНИЕ СОПЕРНИКА";a.menuPage=7;
  }else if(e.name=="room_joined"){
   a.roomCode=jsonStringField(j,"code");const std::string mode=jsonStringField(j,"mode");
   a.networkMode=mode=="extended"?1:0;a.networkHost=false;
   startNetworkSetup(a,a.networkMode?15:10);
  }else if(e.name=="opponent_joined"){
   a.networkStatus="СОПЕРНИК ПОДКЛЮЧИЛСЯ — РАССТАВЬТЕ ФЛОТ";
   startNetworkSetup(a,a.networkMode?15:10);
  }else if(e.name=="opponent_ready"){
   if(a.networkWaiting&&a.networkReadySent)a.notice="СЕРВЕР ПОЛУЧИЛ ГОТОВНОСТЬ СОПЕРНИКА. ЖДЁМ battle_start.";
   else a.notice="СОПЕРНИК ГОТОВ. ОТПРАВЬТЕ СВОЮ РАССТАНОВКУ.";
  }else if(e.name=="battle_start"){
   if(!a.match)continue;
   std::vector<std::pair<std::string,int>>fleet;
   for(const auto&item:jsonObjectArray(j,"ships"))fleet.push_back({jsonStringField(item,"id"),jsonIntField(item,"size")});
   std::vector<naval::Cell>fog;
   for(const auto&value:jsonStringArray(j,"fogCells")){const auto comma=value.find(',');if(comma!=std::string::npos)fog.push_back({std::atoi(value.substr(0,comma).c_str()),std::atoi(value.substr(comma+1).c_str())});}
   a.match->networkSetEnemyFleet(fleet,fog);a.match->networkSetTurn(jsonBoolField(j,"yourTurn"));
   a.placing=false;a.networkReadySent=false;a.networkWaiting=false;a.networkActionPending=false;a.notice.clear();a.battleLog= a.match->playerTurn()?"Матч начался — ваш ход":"Матч начался — ход соперника";
  }else if(e.name=="enemy_shot"&&a.match){
   naval::Cell c{jsonIntField(j,"r"),jsonIntField(j,"c")};auto result=a.match->networkReceiveShot(c);
   if(result.valid){a.fxRow=c.row;a.fxCol=c.col;a.fxOnEnemy=false;a.fxHit=result.hit;a.fxSunk=result.sunk;a.fxStarted=SDL_GetTicks();a.battleLog=result.mineTriggered?"Соперник активировал вашу мину":(result.sunk?"Соперник потопил ваш корабль":(result.hit?"Соперник попал":"Соперник промахнулся"));
    naval_audio::play(result.mineTriggered?naval_audio::Sound::Mine:(result.sunk?naval_audio::Sound::Sunk:(result.hit?naval_audio::Sound::Hit:naval_audio::Sound::Miss)),-0.75f);}
  }else if(e.name=="shot_result"&&a.match){
   a.networkActionPending=false;a.pendingShot=false;a.pendingShotRow=-1;a.pendingShotCol=-1;
   naval::Cell c{jsonIntField(j,"r"),jsonIntField(j,"c")};
   const auto sunkCells=jsonCellPairs(j,"sunkCells");
   const bool hit=jsonBoolField(j,"hit"),sunk=jsonBoolField(j,"sunk"),fog=jsonBoolField(j,"fogAbsorbed"),mine=jsonBoolField(j,"mineTriggered");
   a.match->networkApplyPlayerShot(c,hit,sunk,jsonStringField(j,"sunkId"),sunkCells,fog,mine);
   a.fxRow=c.row;a.fxCol=c.col;a.fxOnEnemy=true;a.fxHit=hit;a.fxSunk=sunk;a.fxStarted=SDL_GetTicks();a.battleLog=mine?"Вы активировали мину соперника":(sunk?"Вы потопили корабль соперника":(hit?"Попадание":"Промах"));
   naval_audio::play(mine?naval_audio::Sound::Mine:(sunk?naval_audio::Sound::Sunk:(hit?naval_audio::Sound::Hit:naval_audio::Sound::Miss)),0.75f);
  }else if(e.name=="enemy_airstrike"&&a.match){
   std::vector<naval::Cell>cells;for(const auto&item:jsonObjectArray(j,"cells"))cells.push_back({jsonIntField(item,"r"),jsonIntField(item,"c")});
   auto result=a.match->networkReceiveAirstrike(cells);a.fxRow=cells.empty()?-1:cells.front().row;a.fxCol=cells.empty()?-1:cells.front().col;a.fxOnEnemy=false;a.fxHit=result.anyHit;a.fxSunk=false;a.fxStarted=SDL_GetTicks();a.activeAirstrike=0;a.battleLog=result.anyHit?"Соперник нанёс авиаудар: есть попадания":"Соперник нанёс авиаудар";setZoom(a,1);a.zoomReturnAt=SDL_GetTicks()+2520;
   naval_audio::play(naval_audio::Sound::Miss,-0.75f);
  }else if(e.name=="airstrike_result"&&a.match){
   a.networkActionPending=false;
   std::vector<naval::AirstrikeCellResult>results;
   for(const auto&item:jsonObjectArray(j,"cells")){
    naval::AirstrikeCellResult v;v.cell={jsonIntField(item,"r"),jsonIntField(item,"c")};
    v.hit=jsonBoolField(item,"hit");v.sunk=jsonBoolField(item,"sunk");v.shipSize=jsonIntField(item,"shipSize");
    v.sunkId=jsonStringField(item,"sunkId");v.sunkCells=jsonCellPairs(item,"sunkCells");results.push_back(v);
   }
   if(a.pendingAirstrike)a.match->networkUseAirstrike(a.pendingAirstrike);
   a.pendingAirstrike=0;
   a.match->networkApplyAirstrikeResults(results);a.battleLog="Авиаудар выполнен";setZoom(a,2);a.zoomReturnAt=SDL_GetTicks()+2520;
  }else if(e.name=="radar_result"&&a.match){
   a.networkActionPending=false;
   a.radarCells.clear();for(const auto&item:jsonObjectArray(j,"cells"))a.radarCells.push_back({{jsonIntField(item,"r"),jsonIntField(item,"c")},jsonBoolField(item,"ship")});
   a.radarExpires=SDL_GetTicks()+8000;a.battleLog="Радар: разведка на 8 секунд";
  }else if(e.name=="game_over"&&a.match){
   a.match->networkFinish(jsonStringField(j,"winner")!="player");
  }else if((e.name=="opponent_left"||e.name=="opponent_surrendered")&&a.match){
   a.match->networkFinish(true);a.notice="СОПЕРНИК ПОКИНУЛ МАТЧ";
  }else if((e.name=="opponent_left"||e.name=="opponent_surrendered")&&!a.match){
   a.networkStatus="СОПЕРНИК ОТКЛЮЧИЛСЯ";
  }else if(e.name=="error_msg"){
   a.networkActionPending=false;a.pendingAirstrike=0;a.pendingShot=false;a.pendingShotRow=-1;a.pendingShotCol=-1;
   if(a.networkWaiting&&a.networkReadySent){a.networkWaiting=false;a.networkReadySent=false;a.placing=true;}
   a.notice=j.size()>1&&j.front()=='"'?j.substr(1,j.size()-2):j;
  }else if(e.name=="send_error"){
   a.networkActionPending=false;a.pendingAirstrike=0;a.pendingShot=false;a.pendingShotRow=-1;a.pendingShotCol=-1;
   const auto split=j.find('|');const std::string event=split==std::string::npos?j:j.substr(0,split);const std::string detail=split==std::string::npos?std::string("ошибка отправки"):j.substr(split+1);
   a.notice="НЕ УДАЛОСЬ ОТПРАВИТЬ "+event+": "+detail;
  }else if(e.name=="transport_error"||e.name=="connect_error"){
   a.networkActionPending=false;a.pendingShot=false;a.pendingShotRow=-1;a.pendingShotCol=-1;
   if(a.networkWaiting&&a.networkReadySent){a.networkWaiting=false;a.networkReadySent=false;a.placing=true;}
   a.notice="СЕТЕВОЕ СОЕДИНЕНИЕ: "+j;
  }else if(e.name=="disconnected"){
   a.networkActionPending=false;a.pendingShot=false;a.pendingShotRow=-1;a.pendingShotCol=-1;
   if(a.networkWaiting&&a.networkReadySent){a.networkWaiting=false;a.networkReadySent=false;a.placing=true;}
   a.notice="СОЕДИНЕНИЕ С СЕРВЕРОМ ЗАКРЫТО";
  }
 }
}
bool restoreOnlineSession(App&a){
 if(a.sessionCookie.empty())return false;
 std::string error;
 if(!naval_net::initialize(error)){
  a.notice="СЕТЬ НЕДОСТУПНА: "+error;
  return false;
 }
 naval_net::HttpResponse response;
 if(!naval_net::request("GET","/api/auth/me","",a.sessionCookie,response,error)){
  a.notice="НЕ УДАЛОСЬ ПРОВЕРИТЬ СЕССИЮ: "+error;
  return false;
 }
 if(response.status==200){
  a.authenticated=true;a.serverOnline=true;a.nextStatusCheck=SDL_GetTicks()+30000;
  a.accountName=jsonStringField(response.body,"username");
  if(!response.sessionCookie.empty())a.sessionCookie=response.sessionCookie;
  a.notice.clear();
  return true;
 }
 if(response.status==401||response.status==403){
  a.sessionCookie.clear();
  a.authenticated=false;
  savePersistentState(a);
  a.notice="СЕССИЯ ИСТЕКЛА — ВОЙДИТЕ СНОВА";
  return false;
 }
 a.notice="СЕРВЕР ОТВЕТИЛ: "+std::to_string(response.status);
 return false;
}
void refreshPlayerStatus(App&a){startApiRequest(a,1);}
void submitAuth(App&a){
 if(a.authMode==2){
  std::string error; naval_net::HttpResponse response;
  if(naval_net::initialize(error)) naval_net::request("POST","/api/auth/logout","{}",a.sessionCookie,response,error);
  a.sessionCookie.clear(); a.authenticated=false; a.accountName.clear();a.leaderboard.clear();a.leaderboardPosition=0;a.nextLeaderboardCheck=0;
  savePersistentState(a); a.authMode=0; a.notice="ВЫ ВЫШЛИ ИЗ АККАУНТА"; return;
 }
 if(a.authUsername.empty()||a.authPassword.empty()){a.notice="ВВЕДИТЕ ЛОГИН И ПАРОЛЬ";return;}
 if(a.authMode==1){
  if(a.authUsername.size()<2||a.authUsername.size()>24){a.notice="ЛОГИН: 2–24 СИМВОЛА";return;}
  for(unsigned char c:a.authUsername)
   if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_')){a.notice="ТОЛЬКО ЛАТИНСКИЕ БУКВЫ, ЦИФРЫ И _";return;}
  bool digit=false; for(unsigned char c:a.authPassword)if(c>='0'&&c<='9')digit=true;
  if(a.authPassword.size()<8||!digit){a.notice="ПАРОЛЬ: ОТ 8 СИМВОЛОВ И ХОТЯ БЫ ОДНА ЦИФРА";return;}
 }
 std::string error;
 if(!naval_net::initialize(error)){a.notice="СЕТЬ: "+error;return;}
 const std::string endpoint=a.authMode==1?"/api/auth/register":"/api/auth/login";
 const std::string body="{\"username\":\""+a.authUsername+"\",\"password\":\""+a.authPassword+"\"}";
 naval_net::HttpResponse response;
 if(!naval_net::request("POST",endpoint,body,"",response,error)){a.notice="ОШИБКА HTTPS: "+error;return;}
 if(response.status!=200){
  const std::string message=jsonStringField(response.body,"error");
  a.notice=message.empty()?"ОШИБКА СЕРВЕРА: "+std::to_string(response.status):message; return;
 }
 if(response.sessionCookie.empty()){a.notice="СЕРВЕР НЕ ВЕРНУЛ COOKIE СЕССИИ";return;}
 a.sessionCookie=response.sessionCookie; a.accountName=jsonStringField(response.body,"username");
 if(a.accountName.empty())a.accountName=a.authUsername;
 a.authenticated=true;a.serverOnline=true;a.nextStatusCheck=SDL_GetTicks()+30000;a.nextLeaderboardCheck=0;a.leaderboard.clear();a.leaderboardPosition=0; a.authPassword.clear(); a.authMode=2; a.notice="АВТОРИЗАЦИЯ УСПЕШНА";
 savePersistentState(a);
}
void authKeyPress(App&a){
 if(a.authMode==2){submitAuth(a);return;}
 const int row=a.authKey/10,col=a.authKey%10;
 const std::array<std::string,4> letters{"1234567890","QWERTYUIOP","ASDFGHJKL_","ZXCVBNM-"};
 const std::array<std::string,4> symbols{"!@#$%^&*()","[]{}?/|~<>", ".,:;=+_-()", "!?%$&^*@"};
 const auto&rows=a.authSymbols?symbols:letters;
 if(row==3&&col==8){std::string&v=a.authFocus==0?a.authUsername:a.authPassword;if(!v.empty())v.pop_back();return;}
 if(row==3&&col==9){if(a.authFocus==0)a.authUsername.clear();else a.authPassword.clear();return;}
 char ch=rows[row][col];
 if(!a.authSymbols&&!a.authCaps&&ch>='A'&&ch<='Z')ch=static_cast<char>(ch-'A'+'a');
 std::string&field=a.authFocus==0?a.authUsername:a.authPassword;
 const std::size_t limit=a.authFocus==0?24:128;
 if(field.size()<limit)field.push_back(ch);
}
void menuConfirm(App&a){
 if(a.menuPage==0){if(a.menu==0){a.menuPage=1;a.menu=0;}else if(a.menu==1){a.menuPage=2;a.menu=0;}else if(a.menu==2){a.menuPage=3;a.menu=0;}else if(a.menu==3&&a.authenticated&&a.serverOnline){a.menuPage=8;a.menu=0;refreshLeaderboard(a);}else a.running=false;return;}
 if(a.menuPage==1){if(a.menu==0)a.difficulty=(a.difficulty+1)%3;else if(a.menu==1)startMatch(a,10);else if(a.menu==2)startMatch(a,15);else menuBack(a);return;}
 if(a.menuPage==2){if(a.menu==0&&!a.authenticated&&!a.sessionCookie.empty())restoreOnlineSession(a);if(a.menu==0){if(!a.authenticated){a.menuPage=4;a.authMode=0;a.authFocus=0;a.authKey=0;}else{a.menuPage=5;a.menu=0;}}else if(a.menu==1)a.notice="ЛОКАЛЬНАЯ ИГРА БУДЕТ ИСПОЛЬЗОВАТЬ ОФЛАЙН-НИКНЕЙМ";else menuBack(a);return;}
 if(a.menuPage==5){
  if(a.menu==0)a.networkMode=1-a.networkMode;
  else if(a.menu==1){
   a.socket=std::make_unique<naval_net::SocketIoClient>();std::string error;
   if(!a.socket->connect(a.sessionCookie,error)){a.notice="СОЕДИНЕНИЕ: "+error;a.socket.reset();return;}
   a.networkGame=true;a.networkHost=true;a.networkReadySent=false;
   const std::string payload="{\"mode\":\""+std::string(a.networkMode==0?"classic":"extended")+"\"}";
   if(!a.socket->emit("create_room",payload,error)){a.notice="НЕ УДАЛОСЬ СОЗДАТЬ КОМНАТУ: "+error;a.socket->disconnect();a.socket.reset();return;}
   a.menuPage=7;a.networkStatus="СОЗДАЁМ КОМНАТУ...";a.notice.clear();
  }else if(a.menu==2){a.menuPage=6;a.roomCodeInput.clear();a.roomKey=0;a.notice.clear();}
  else menuBack(a);
  return;
 }
 if(a.menuPage==8){refreshLeaderboard(a);return;}
 if(a.menuPage==6){return;}
 if(a.menuPage==4){menuBack(a);return;}
 if(a.menuPage==3){if(a.menu==1)a.notice="ДОСТУПЕН ПОКА ТОЛЬКО РУССКИЙ ЯЗЫК";else if(a.menu==2)menuBack(a);}
}
SDL_Color cellFill(int value,bool own){
    if(value==1&&own)return {18,76,112,255};
    if(value==2)return {139,68,17,255};       // damaged: burning orange
    if(value==3)return {8,38,61,255};
    if(value==4)return {126,14,30,255};       // sunk: deep red
    return {8,38,61,255};
}
void drawCell(SDL_Renderer*r,int x,int y,int cell,int value,bool own,bool selected,bool reveal,
              bool fog,bool mine,bool crater,bool radar,bool radarShip){
    const bool damaged=value==2&&!fog;
    const bool sunk=value==4&&!fog;
    SDL_Color fill=cellFill(value,own);
    if(fog&&!own)fill={54,62,101,255};
    if(value==1&&!own&&!reveal&&!fog)fill={8,38,61,255};
    // Vita's GXM renderer has a limited command buffer. Rounded cells used\n    // four scanline circles each; a 15x15 zoom could enqueue thousands of\n    // tiny draw calls per frame. Flat cell fills keep the same palette while\n    // sharply reducing GPU command pressure.\n    rect(r,x+1,y+1,cell-2,cell-2,fill);
    if(damaged){
        // Warm inner glow gives the same orange, burning read as the web board.
        if(cell>=18){
            rect(r,x+3,y+3,cell-6,cell-6,{158,76,18,255});
            rect(r,x+5,y+5,cell-10,cell-10,{183,91,20,255});
        }
        outline(r,x+1,y+1,cell-2,cell-2,{255,140,0,255});
    }else if(sunk){
        if(cell>=18)rect(r,x+3,y+3,cell-6,cell-6,{151,17,35,255});
        outline(r,x+1,y+1,cell-2,cell-2,{204,17,34,255});
    }else{
        outline(r,x+1,y+1,cell-2,cell-2,
            radar?SDL_Color{255,210,92,255}:
            (selected?CYAN:(fog?SDL_Color{132,137,202,255}:
            (value==1&&own?SDL_Color{24,135,169,255}:SDL_Color{17,67,91,255}))));
    }

    if(value==1&&own){
        roundRect(r,x+cell/4,y+cell/4,cell/2,cell/2,2,{48,155,183,255});
        circle(r,x+cell/2,y+cell/2,cell>=24?2:1,{166,235,242,255});
    }else if(damaged){
        // A small flickering flame plus rising embers. Keep it compact on
        // the minimised field so it never obscures neighbouring cells.
        const Uint32 tick=SDL_GetTicks();
        const int cx=x+cell/2, cy=y+cell/2;
        if(cell>=18){
            const int pulse=static_cast<int>((tick/95)%3);
            circle(r,cx,cy+1,cell>=24?5:4,{255,103,0,255});
            circle(r,cx,cy+1,cell>=24?3:2,{255,190,45,255});
            circle(r,cx,cy+2,cell>=24?1:1,{255,239,150,255});
            for(int i=0;i<3;++i){
                const int phase=static_cast<int>((tick/75+i*5)%13);
                const int sx=cx+(i-1)*(cell>=24?5:4);
                const int sy=cy-4-phase/3;
                const int radius=(i==pulse)?2:1;
                circle(r,sx,sy,radius,i==pulse?SDL_Color{255,205,75,255}:SDL_Color{255,132,25,220});
            }
        }else{
            circle(r,cx,cy,1,{255,174,45,255});
            if(((tick/180)+x+y)%2==0)circle(r,cx,cy-2,1,{255,224,120,255});
        }
    }else if(sunk){
        const SDL_Color cross{255,102,119,255};
        const int inset=cell>=18?cell/4:2;
        line(r,x+inset,y+inset,x+cell-inset-1,y+cell-inset-1,cross);
        line(r,x+cell-inset-1,y+inset,x+inset,y+cell-inset-1,cross);
        if(cell>=24){
            circle(r,x+cell/2,y+cell/2,1,{255,190,195,255});
        }
    }else if(!fog&&value==3){
        line(r,x+cell/3,y+cell/3,x+cell*2/3,y+cell*2/3,{80,155,181,255});
        line(r,x+cell*2/3,y+cell/3,x+cell/3,y+cell*2/3,{80,155,181,255});
    }

    if(fog){
        line(r,x+cell/4,y+cell/3,x+cell*3/4,y+cell/3,{132,137,202,180});
        line(r,x+cell/3,y+cell*2/3,x+cell*2/3,y+cell*2/3,{132,137,202,180});
    }
    if(mine){
        circle(r,x+cell/2,y+cell/2,cell>=24?6:4,{255,190,76,255});
        line(r,x+cell/2,y+cell/2-5,x+cell/2,y+cell/2+5,{70,42,12,255});
        line(r,x+cell/2-5,y+cell/2,x+cell/2+5,y+cell/2,{70,42,12,255});
    }
    if(crater){
        circle(r,x+cell/2,y+cell/2,cell>=24?6:4,{67,77,89,255});
        line(r,x+cell/2-4,y+cell/2-4,x+cell/2+4,y+cell/2+4,{176,188,197,255});
        line(r,x+cell/2+4,y+cell/2-4,x+cell/2-4,y+cell/2+4,{176,188,197,255});
    }
    if(radar){
        circle(r,x+cell/2,y+cell/2,cell>=24?7:5,radarShip?SDL_Color{255,90,75,255}:SDL_Color{255,221,105,255});
        if(radarShip)circle(r,x+cell/2,y+cell/2,cell>=24?3:2,{255,245,225,255});
    }
}
bool radarInfo(const App&a,naval::Cell cell,bool&ship);
// Shared animated geometry keeps rendering and front-touch hit testing in sync.
struct FieldView { float x, y, cell; };
float mix(float a,float b,float t){return a+(b-a)*t;}
FieldView fieldView(const App&a,bool own){
 const int n=a.boardSize;
 const float baseCell=a.boardSize==15?22.0f:29.0f;
 const float amount=std::abs(a.zoomBlend);
 const bool focused=own?a.zoomBlend<0:a.zoomBlend>0;
 const float targetCell=focused?420.0f/n:(a.boardSize==15?8.0f:10.0f);
 const float baseX=own?105.0f:569.0f;
 const float targetX=focused?(W-n*targetCell)/2.0f:(own?300.0f:560.0f);
 const float targetY=focused?75.0f:250.0f;
 return {mix(baseX,targetX,amount),mix(150.0f,targetY,amount),mix(baseCell,targetCell,amount)};
}
void updateZoomAnimation(App&a){
 const float t=std::clamp((SDL_GetTicks()-a.zoomStarted)/75.0f,0.0f,1.0f);
 const float eased=t*t*(3.0f-2.0f*t);
 a.zoomBlend=mix(a.zoomFrom,a.zoomTarget,eased);
}
void setZoom(App&a,int field){
 updateZoomAnimation(a);
 if(a.zoomField==field)return;
 a.zoomField=field;
 a.zoomFrom=a.zoomBlend;
 a.zoomTarget=field==1?-1.0f:(field==2?1.0f:0.0f);
 a.zoomStarted=SDL_GetTicks();
}
void refreshHeldZoom(App&a){setZoom(a,a.placingMineMode?1:(a.leftShoulderHeld?1:(a.rightShoulderHeld?2:0)));}
void drawField(SDL_Renderer*r,const App&a,bool own){
 const auto&m=*a.match;const int n=m.size();const FieldView v=fieldView(a,own);
 const auto&b=own?m.playerBoard():m.enemyBoard();
 const int extent=static_cast<int>(n*v.cell);
 const int x=static_cast<int>(std::lround(v.x)),y=static_cast<int>(std::lround(v.y));
 const int cell=std::max(8,static_cast<int>(std::lround(v.cell)));
 const int fontSize=cell>=24?14:(cell>=18?10:8);
 const int labelSize=cell>=24?11:(cell>=18?8:6);
 const bool fullScreen=std::abs(a.zoomBlend)>0.5f && (own?(a.zoomBlend<0):(a.zoomBlend>0));
 if(!fullScreen){
  panel(r,x-28,y-67,extent+56,extent+80);
  text(r,x-6,y-55,own?"МОЁ ПОЛЕ":"ПОЛЕ ПРОТИВНИКА",fontSize,{90,203,220,255},true);
  const auto alive=[](const naval::Board&board){int count=0;for(const auto&ship:board.ships)if(!ship.sunk)++count;return count;};
  text(r,x+extent-42,y-54,std::to_string(alive(b))+"/"+std::to_string(b.ships.size()),labelSize,MUTED,true);
  accent(r,x-6,y-30,extent+12);
  for(int c=0;c<n;++c) text(r,x+c*cell+(cell>=24?8:(cell>=18?5:2)),y-19,std::string(1,static_cast<char>('A'+c)),labelSize,MUTED,true);
 }
 for(int row=0;row<n;++row){
  if(!fullScreen) text(r,x-(cell>=24?23:(cell>=18?15:10)),y+row*cell+(cell>=24?8:(cell>=18?5:2)),std::to_string(row+1),labelSize,MUTED,true);
  for(int col=0;col<n;++col){
   const int px=x+col*cell,py=y+row*cell;
   bool selected=(a.placingMineMode?own:!own)&&row==a.row&&col==a.col&&!m.over()&&m.playerTurn();
   if(!own&&a.activeAirstrike&&std::abs(row-a.row)<=1&&std::abs(col-a.col)<=1)selected=true;
   bool radarShip=false;const bool radar=!own&&radarInfo(a,{row,col},radarShip);
   drawCell(r,px,py,cell,b.cells[row][col],own,selected,!own&&m.over()&&!m.playerWon(),
    own?m.playerFog({row,col}):m.enemyFog({row,col}),
    own&&m.playerMine({row,col}),
    own?m.playerCrater({row,col}):m.enemyCrater({row,col}),radar,radarShip);
   if(!own&&a.pendingShot&&a.pendingShotRow==row&&a.pendingShotCol==col){
    const bool bright=((SDL_GetTicks()/180)%2)==0;
    const SDL_Color pulse=bright?SDL_Color{255,220,110,255}:SDL_Color{0,220,255,255};
    outline(r,px+1,py+1,cell-2,cell-2,pulse);
    if(cell>=18){outline(r,px+4,py+4,cell-8,cell-8,pulse);circle(r,px+cell/2,py+cell/2,2,pulse);}
   }
  }
 }
 
}
void battleFooter(SDL_Renderer*r,const App&a){
 rect(r,0,505,W,39,{2,8,19,235}); line(r,0,505,W,505,{15,62,86,255});
 if(a.gameOverSplashStarted&&SDL_GetTicks()<a.gameOverSplashUntil){text(r,370,516,"РЕЗУЛЬТАТ МАТЧА...",13,CYAN,true);return;}
 const auto&m=*a.match; const bool turn=m.playerTurn()&&!m.over();
 const bool air=(m.playerAirstrikeUnlocked(1)&&!m.playerAirstrikeUsed(1))||(m.playerAirstrikeUnlocked(2)&&!m.playerAirstrikeUsed(2));
 const bool radar=m.playerRadarUnlocked()&&!m.playerRadarUsed();
 const bool mines=m.playerMinesAvailable()>0;
 struct Hint{std::string label;bool enabled;};
 std::vector<Hint> hints;
 if(m.over()){hints.push_back({"× — Повторить",true});hints.push_back({"○ — В меню",true});}
 else {
  hints.push_back({"× — Огонь",turn});
  int airCount=(m.playerAirstrikeUnlocked(1)&&!m.playerAirstrikeUsed(1))+(m.playerAirstrikeUnlocked(2)&&!m.playerAirstrikeUsed(2));
  hints.push_back({std::string("□ — Авиаудар")+(airCount?" (x"+std::to_string(airCount)+")":""),turn&&air});
  hints.push_back({std::string("△ — Радар")+(radar?" (x1)":""),turn&&radar});
  hints.push_back({std::string("○ — Мины")+(mines?" (x"+std::to_string(m.playerMinesAvailable())+")":""),turn&&mines});
 }
 int x=26;
 for(const auto&h:hints){
  SDL_Color c=h.enabled?SDL_Color{170,205,220,255}:SDL_Color{65,82,98,255};
  text(r,x,516,h.label,13,c,true);
  SDL_Texture*t=getText(r,h.label,true,c);int w=0,hh=0;if(t)SDL_QueryTexture(t,nullptr,nullptr,&w,&hh);
  x+=w+17;
 }
 text(r,790,516,"L / R — ПОЛЯ",12,MUTED,true);
}
void board(SDL_Renderer*r,const App&a){
 background(r);if(!a.match)return;const auto&m=*a.match;
 text(r,32,18,m.size()==15?"РАСШИРЕННЫЙ БОЙ  /  15 × 15":"КЛАССИЧЕСКИЙ БОЙ  /  10 × 10",22,TEXT,true);
 const std::string status=m.over()?(m.playerWon()?"ПОБЕДА":"ПОРАЖЕНИЕ"):(a.networkWaiting?"ОЖИДАНИЕ СОПЕРНИКА":(m.playerTurn()?"ВАШ ХОД":"ХОД СОПЕРНИКА"));
 text(r,34,49,status,12,m.over()?SDL_Color{255,197,112,255}:(m.playerTurn()?CYAN:SDL_Color{255,165,115,255}),true);
 roundRect(r,690,12,238,66,7,{4,20,37,238});outline(r,690,12,238,66,{20,83,110,255});
 text(r,704,18,"ЖУРНАЛ БОЯ",9,CYAN,true);
 text(r,704,35,a.battleLog.empty()?(m.playerTurn()?"Выберите цель":"Ожидание хода"):a.battleLog,10,TEXT,true);
 text(r,704,53,m.over()?(m.playerWon()?"Матч завершён: победа":"Матч завершён: поражение"):(m.playerTurn()?"Сейчас ходите вы":"Сейчас ход соперника"),9,MUTED,true);
 if(a.activeAirstrike)text(r,34,70,"ВЫБЕРИТЕ ЦЕНТР АВИАУДАРА",10,{255,196,100,255},true);
 if(a.zoomField==1)drawField(r,a,true);
 else if(a.zoomField==2)drawField(r,a,false);
 else {drawField(r,a,true);drawField(r,a,false);}
 if(a.fxRow>=0&&SDL_GetTicks()-a.fxStarted<520){
  const FieldView v=fieldView(a,!a.fxOnEnemy);const int cell=std::max(8,static_cast<int>(std::lround(v.cell)));
  Uint32 age=SDL_GetTicks()-a.fxStarted;int cx=static_cast<int>(v.x)+a.fxCol*cell+cell/2,cy=static_cast<int>(v.y)+a.fxRow*cell+cell/2;
  SDL_Rect clip{static_cast<int>(v.x),static_cast<int>(v.y),a.boardSize*cell,a.boardSize*cell};SDL_RenderSetClipRect(r,&clip);
  SDL_Color glow=a.fxSunk?SDL_Color{255,194,88,230}:(a.fxHit?SDL_Color{255,104,72,220}:SDL_Color{70,205,235,210});
  for(int ring=0;ring<3;++ring){int rad=static_cast<int>((age/520.0)*18)+ring*5;if(rad<2)rad=2;color(r,glow);for(int deg=0;deg<360;deg+=8){double q=deg*3.141592653589793/180.0;SDL_RenderDrawPoint(r,cx+static_cast<int>(std::cos(q)*rad),cy+static_cast<int>(std::sin(q)*rad));}}SDL_RenderSetClipRect(r,nullptr);
 }
 if(a.gameOverSplashStarted&&SDL_GetTicks()<a.gameOverSplashUntil){
  roundRect(r,245,205,470,132,14,{2,14,29,242});outline(r,245,205,470,132,{0,195,220,255});
  const std::string result=m.playerWon()?"ПОБЕДА":"ПОРАЖЕНИЕ";
  TTF_SetFontSize(fontBold,58);
  SDL_Texture*t=getText(r,result,true,m.playerWon()?SDL_Color{72,235,165,255}:SDL_Color{255,104,104,255});
  if(t){int tw=0,th=0;SDL_QueryTexture(t,nullptr,nullptr,&tw,&th);SDL_Rect d{(W-tw)/2,236,tw,th};SDL_RenderCopy(r,t,nullptr,&d);}
  TTF_SetFontSize(fontBold,18);
  text(r,405,300,"МАТЧ ЗАВЕРШЁН",13,TEXT,true);
 }
 battleFooter(r,a);
}
bool radarInfo(const App&a,naval::Cell cell,bool&ship){
 if(SDL_GetTicks()>=a.radarExpires)return false;
 for(const auto&scan:a.radarCells)if(scan.cell.row==cell.row&&scan.cell.col==cell.col){ship=scan.ship;return true;}
 return false;
}
void move(App&a,int dx,int dy){if(a.battle&&a.match){int n=a.match->size();a.col=std::clamp(a.col+dx,0,n-1);a.row=std::clamp(a.row+dy,0,n-1);}else if(!a.battle){if(dy<0)menuMove(a,-1);else if(dy>0)menuMove(a,1);else if(a.menuPage==3&&a.menu==0)a.volume=std::clamp(a.volume+(dx>0?5:-5),0,100);}}
void setMoveDirection(App&a,int dx,int dy,bool immediate){if(dx==a.moveDx&&dy==a.moveDy)return;a.moveDx=dx;a.moveDy=dy;a.moveRepeating=false;if(dx||dy){if(immediate)move(a,dx,dy);a.nextMove=SDL_GetTicks()+230;}}
void updateMovement(App&a){if((!a.moveDx&&!a.moveDy)||SDL_GetTicks()<a.nextMove)return;move(a,a.moveDx,a.moveDy);a.moveRepeating=true;a.nextMove=SDL_GetTicks()+92;}
void playerFire(App&a){
 if(!a.match||a.match->over())return;
 if(!a.match->playerTurn()){a.notice="СЕЙЧАС ХОД СОПЕРНИКА — ДОЖДИТЕСЬ СВОЕГО ХОДА";a.battleLog="Ожидание хода соперника";return;}
 if(a.networkGame){
  if(a.networkActionPending)return;
  if(!a.socket||!a.socket->connected()){a.notice="СОЕДИНЕНИЕ С СЕРВЕРОМ ПОТЕРЯНО";return;}
  std::string error;
  if(a.activeAirstrike){
   const int which=a.activeAirstrike;
   if(!a.match->networkCanAirstrike({a.row,a.col})){a.notice="В ЗОНЕ АВИАУДАРА ЕСТЬ УЖЕ ОБСТРЕЛЯННЫЕ КЛЕТКИ";a.battleLog="Выберите другой центр авиаудара";return;}
   if(!a.match->playerAirstrikeUnlocked(which)||a.match->playerAirstrikeUsed(which)){a.notice="АВИАУДАР УЖЕ ИСПОЛЬЗОВАН ИЛИ НЕДОСТУПЕН";a.activeAirstrike=0;return;}
   std::string cells="[";
   bool first=true;
   for(int dr=-1;dr<=1;++dr)for(int dc=-1;dc<=1;++dc){
    naval::Cell c{a.row+dr,a.col+dc};if(c.row<0||c.col<0||c.row>=a.boardSize||c.col>=a.boardSize)continue;
    if(!first)cells+=",";first=false;cells+="{\"r\":"+std::to_string(c.row)+",\"c\":"+std::to_string(c.col)+"}";
   }
   cells+="]";
   const std::string payload="{\"whichStrike\":\"airstrike"+std::to_string(which)+"\",\"cells\":"+cells+"}";
   if(!a.socket->emit("player_airstrike",payload,error))a.notice="ОШИБКА АВИАУДАРА: "+error;
   else {a.networkActionPending=true;a.pendingAirstrike=which;a.activeAirstrike=0;a.battleLog="Авиаудар отправлен серверу";}
   return;
  }
  const std::string payload="{\"r\":"+std::to_string(a.row)+",\"c\":"+std::to_string(a.col)+"}";
  if(a.match->enemyHasShot({a.row,a.col})){a.notice="ЭТА КЛЕТКА УЖЕ ОБСТРЕЛЯНА";return;}
  if(!a.socket->emit("player_shoot",payload,error))a.notice="ОШИБКА ВЫСТРЕЛА: "+error;else{a.networkActionPending=true;a.pendingShot=true;a.pendingShotRow=a.row;a.pendingShotCol=a.col;a.pendingShotAt=SDL_GetTicks();a.battleLog="Выстрел отправлен — ждём ответ сервера";}
  return;
 }
 if(a.activeAirstrike){
  const auto result=a.match->playerAirstrike({a.row,a.col},a.activeAirstrike);
  if(!result.valid){a.notice="НЕДОПУСТИМАЯ ЦЕЛЬ ДЛЯ АВИАУДАРА";return;}
  a.fxRow=a.row;a.fxCol=a.col;a.fxOnEnemy=true;a.fxHit=result.anyHit;
  a.fxSunk=std::any_of(result.cells.begin(),result.cells.end(),[](const naval::AirstrikeCellResult&cell){return cell.sunk;});
  a.fxStarted=SDL_GetTicks();a.activeAirstrike=0;a.battleLog=result.anyHit?"Авиаудар: есть попадания":"Авиаудар: без попаданий";setZoom(a,2);a.zoomReturnAt=SDL_GetTicks()+2520;
  naval_audio::play(result.gameOver?naval_audio::Sound::Win:(a.fxSunk?naval_audio::Sound::Sunk:(result.anyHit?naval_audio::Sound::Hit:naval_audio::Sound::Miss)),0.75f);
  if(!a.match->over()&&!a.match->playerTurn())a.nextAi=SDL_GetTicks()+1000;
  return;
 }
 auto result=a.match->playerShoot({a.row,a.col});
 if(result.valid){a.fxRow=a.row;a.fxCol=a.col;a.fxOnEnemy=true;a.fxHit=result.hit;a.fxSunk=result.sunk;a.fxStarted=SDL_GetTicks();a.battleLog=result.mineTriggered?"Вы активировали мину соперника":(result.sunk?"Вы потопили корабль соперника":(result.hit?"Попадание":"Промах"));naval_audio::play(result.gameOver?naval_audio::Sound::Win:(result.mineTriggered?naval_audio::Sound::Mine:(result.sunk?naval_audio::Sound::Sunk:(result.hit?naval_audio::Sound::Hit:naval_audio::Sound::Miss))),0.75f);}
 if(result.valid&&!a.match->over()&&!a.match->playerTurn())a.nextAi=SDL_GetTicks()+1000;
}
void button(App&a,SDL_Renderer*r,SDL_GameControllerButton b){
 if(a.battle&&a.match&&a.match->over()){
  if(a.gameOverSplashStarted&&SDL_GetTicks()<a.gameOverSplashUntil)return;
  if(b==SDL_CONTROLLER_BUTTON_A){
   if(a.networkGame){
    if(a.socket){std::string ignored;a.socket->emit("leave_room","{}",ignored);a.socket->disconnect();a.socket.reset();}
    const int mode=a.boardSize==15?1:0;a.match.reset();a.battle=false;a.networkWaiting=false;a.networkReadySent=false;
    a.gameOverSplashStarted=false;a.gameOverSplashUntil=0;a.networkMode=mode;a.networkGame=true;a.networkHost=true;
    a.socket=std::make_unique<naval_net::SocketIoClient>();std::string error;
    if(!a.socket->connect(a.sessionCookie,error)){a.socket.reset();a.networkGame=false;a.menuPage=5;a.menu=1;a.notice="СОЕДИНЕНИЕ: "+error;return;}
    const std::string payload=mode==0?"{\"mode\":\"classic\"}":"{\"mode\":\"extended\"}";
    if(!a.socket->emit("create_room",payload,error)){a.socket->disconnect();a.socket.reset();a.networkGame=false;a.menuPage=5;a.menu=1;a.notice="НЕ УДАЛОСЬ СОЗДАТЬ КОМНАТУ: "+error;return;}
    a.menuPage=7;a.menu=0;a.networkStatus="СОЗДАЁМ НОВУЮ КОМНАТУ...";a.notice.clear();
   }else startMatch(a,a.boardSize);
  }else if(b==SDL_CONTROLLER_BUTTON_B){
   if(a.socket){std::string ignored;a.socket->emit("leave_room","{}",ignored);a.socket->disconnect();a.socket.reset();}
   a.networkGame=false;a.networkWaiting=false;a.battle=false;a.match.reset();a.gameOverSplashStarted=false;a.gameOverSplashUntil=0;a.menuPage=0;a.menu=0;
  }
  return;
 }
 if(a.confirmExit){if(b==SDL_CONTROLLER_BUTTON_A){a.confirmExit=false;const bool wasNetwork=a.networkGame;if(a.socket){std::string error;a.socket->emit("player_surrender","{}",error);a.socket->disconnect();a.socket.reset();}a.networkGame=false;a.networkWaiting=false;a.networkActionPending=false;a.battle=false;a.placing=false;a.placingMineMode=false;a.match.reset();a.leftShoulderHeld=false;a.rightShoulderHeld=false;setZoom(a,0);a.menuPage=wasNetwork?5:0;a.menu=wasNetwork?1:0;}else if(b==SDL_CONTROLLER_BUTTON_B||b==SDL_CONTROLLER_BUTTON_START)a.confirmExit=false;return;}if(a.battle&&b==SDL_CONTROLLER_BUTTON_START){a.confirmExit=true;return;}if(!a.battle&&a.menuPage==8){if(b==SDL_CONTROLLER_BUTTON_A)refreshLeaderboard(a);else if(b==SDL_CONTROLLER_BUTTON_B)menuBack(a);return;}
 if(!a.battle&&a.menuPage==6){
 if(b==SDL_CONTROLLER_BUTTON_DPAD_UP)a.roomKey=(a.roomKey+8)%16;
 if(b==SDL_CONTROLLER_BUTTON_DPAD_DOWN)a.roomKey=(a.roomKey+8)%16;
 if(b==SDL_CONTROLLER_BUTTON_DPAD_LEFT)a.roomKey=(a.roomKey+15)%16;
 if(b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)a.roomKey=(a.roomKey+1)%16;
 if(b==SDL_CONTROLLER_BUTTON_A&&a.roomCodeInput.size()<6)a.roomCodeInput.push_back(a.roomKey<10?static_cast<char>('0'+a.roomKey):static_cast<char>('A'+a.roomKey-10));
 if(b==SDL_CONTROLLER_BUTTON_Y&&!a.roomCodeInput.empty())a.roomCodeInput.pop_back();
 if(b==SDL_CONTROLLER_BUTTON_X){
  if(a.roomCodeInput.size()!=6){a.notice="КОД ДОЛЖЕН СОДЕРЖАТЬ 6 СИМВОЛОВ";return;}
  a.socket=std::make_unique<naval_net::SocketIoClient>();std::string error;
  if(!a.socket->connect(a.sessionCookie,error)){a.notice="СОЕДИНЕНИЕ: "+error;a.socket.reset();return;}
  a.networkGame=true;a.networkHost=false;a.networkReadySent=false;
  const std::string payload="{\"code\":\""+a.roomCodeInput+"\"}";
  if(!a.socket->emit("join_room",payload,error)){a.notice="НЕ УДАЛОСЬ ПОДКЛЮЧИТЬСЯ: "+error;a.socket->disconnect();a.socket.reset();a.networkGame=false;return;}
  a.networkStatus="ПОДКЛЮЧАЕМСЯ К КОМНАТЕ...";
 }
 if(b==SDL_CONTROLLER_BUTTON_B)menuBack(a);
 return;
}
if(!a.battle&&a.menuPage==7){if(b==SDL_CONTROLLER_BUTTON_B)menuBack(a);return;}
if(!a.battle&&a.menuPage==4){
 if(a.authMode==2){if(b==SDL_CONTROLLER_BUTTON_X||b==SDL_CONTROLLER_BUTTON_A)submitAuth(a);else if(b==SDL_CONTROLLER_BUTTON_B)menuBack(a);return;}
 if(b==SDL_CONTROLLER_BUTTON_DPAD_UP)a.authKey=(a.authKey+30)%40;
 if(b==SDL_CONTROLLER_BUTTON_DPAD_DOWN)a.authKey=(a.authKey+10)%40;
 if(b==SDL_CONTROLLER_BUTTON_DPAD_LEFT)a.authKey=(a.authKey+39)%40;
 if(b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)a.authKey=(a.authKey+1)%40;
 if(b==SDL_CONTROLLER_BUTTON_A)authKeyPress(a);
 if(b==SDL_CONTROLLER_BUTTON_BACK)a.authCaps=!a.authCaps;
 if(b==SDL_CONTROLLER_BUTTON_START)a.authSymbols=!a.authSymbols;
 if(b==SDL_CONTROLLER_BUTTON_Y)a.authFocus=1-a.authFocus;
 if(b==SDL_CONTROLLER_BUTTON_X)submitAuth(a);
 if(b==SDL_CONTROLLER_BUTTON_LEFTSHOULDER)a.authMode=0;
 if(b==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)a.authMode=1;
 if(b==SDL_CONTROLLER_BUTTON_B)menuBack(a);
 return;
}
if(!a.battle){if(b==SDL_CONTROLLER_BUTTON_DPAD_UP)menuMove(a,-1);if(b==SDL_CONTROLLER_BUTTON_DPAD_DOWN)menuMove(a,1);if(b==SDL_CONTROLLER_BUTTON_DPAD_LEFT&&a.menuPage==3&&a.menu==0)a.volume=std::clamp(a.volume-5,0,100);if(b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT&&a.menuPage==3&&a.menu==0)a.volume=std::clamp(a.volume+5,0,100);if(b==SDL_CONTROLLER_BUTTON_DPAD_LEFT&&a.menuPage==1&&a.menu==0)a.difficulty=(a.difficulty+2)%3;if(b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT&&a.menuPage==1&&a.menu==0)a.difficulty=(a.difficulty+1)%3;if(b==SDL_CONTROLLER_BUTTON_A)menuConfirm(a);if(b==SDL_CONTROLLER_BUTTON_B)menuBack(a);return;}if(!a.placing&&b==SDL_CONTROLLER_BUTTON_LEFTSHOULDER){a.leftShoulderHeld=true;refreshHeldZoom(a);return;}if(!a.placing&&b==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER){a.rightShoulderHeld=true;refreshHeldZoom(a);return;}
if(!a.placing&&b==SDL_CONTROLLER_BUTTON_Y){
 if(a.networkGame){std::string error;if(a.networkActionPending){a.notice="ОЖИДАНИЕ ОТВЕТА СЕРВЕРА";}else if(a.match->networkUseRadar()){if(!a.socket->emit("player_radar","{}",error))a.notice="ОШИБКА РАДАРА: "+error;else{a.networkActionPending=true;a.notice="РАДАР ЗАПРОШЕН";}}else a.notice="РАДАР НЕДОСТУПЕН ИЛИ УЖЕ ИСПОЛЬЗОВАН";}
 else{const auto scan=a.match->usePlayerRadar();if(scan.valid){a.radarCells=scan.cells;a.radarExpires=SDL_GetTicks()+8000;a.notice="РАДАР АКТИВЕН / 8 СЕКУНД";}else a.notice="РАДАР НЕДОСТУПЕН ИЛИ УЖЕ ИСПОЛЬЗОВАН";}return;}
if(!a.placing&&b==SDL_CONTROLLER_BUTTON_X){
 if(!a.match->playerTurn()){a.notice="АВИАУДАР ДОСТУПЕН ТОЛЬКО В ВАШ ХОД";return;}
  if(a.activeAirstrike==0){
  if(a.match->playerAirstrikeUnlocked(1)&&!a.match->playerAirstrikeUsed(1))a.activeAirstrike=1;
  else if(a.match->playerAirstrikeUnlocked(2)&&!a.match->playerAirstrikeUsed(2))a.activeAirstrike=2;
  if(a.activeAirstrike){a.leftShoulderHeld=false;a.rightShoulderHeld=false;setZoom(a,2);a.battleLog="Выберите центр авиаудара";}
 }else if(a.activeAirstrike==1&&a.match->playerAirstrikeUnlocked(2)&&!a.match->playerAirstrikeUsed(2))a.activeAirstrike=2;
 else a.activeAirstrike=0;
 a.notice=a.activeAirstrike?"АВИАУДАР "+std::to_string(a.activeAirstrike)+" / ВЫБЕРИТЕ ЦЕНТР":"АВИАУДАР ОТМЕНЁН";
 return;
}
if(b==SDL_CONTROLLER_BUTTON_DPAD_UP)setMoveDirection(a,0,-1,true);if(b==SDL_CONTROLLER_BUTTON_DPAD_DOWN)setMoveDirection(a,0,1,true);if(b==SDL_CONTROLLER_BUTTON_DPAD_LEFT)setMoveDirection(a,-1,0,true);if(b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)setMoveDirection(a,1,0,true);if(a.placing&&a.match){if(b==SDL_CONTROLLER_BUTTON_X)a.placementHorizontal=!a.placementHorizontal;if(b==SDL_CONTROLLER_BUTTON_A){if(a.match->placePlayerShip({a.row,a.col},a.placementHorizontal)){naval_audio::play(naval_audio::Sound::Hit,-0.75f);finishPlacement(a);}else{naval_audio::play(naval_audio::Sound::Miss,-0.75f);a.notice="НЕЛЬЗЯ ПОСТАВИТЬ КОРАБЛЬ В ЭТУ ПОЗИЦИЮ";}}if(b==SDL_CONTROLLER_BUTTON_Y){try{a.match->autoPlaceRemainingPlayerShips();finishPlacement(a);}catch(const std::exception&e){a.notice=e.what();}}if(b==SDL_CONTROLLER_BUTTON_B){const bool wasNetwork=a.networkGame;if(a.socket){std::string error;a.socket->emit("leave_room","{}",error);a.socket->disconnect();a.socket.reset();}a.networkGame=false;a.battle=false;a.placing=false;a.match.reset();if(wasNetwork){a.menuPage=5;a.menu=1;}}return;}if(b==SDL_CONTROLLER_BUTTON_A){if(a.match&&a.match->over()){if(a.networkGame){if(a.socket){a.socket->disconnect();a.socket.reset();}a.networkGame=false;a.battle=false;a.match.reset();a.menuPage=5;a.menu=1;}else startMatch(a,a.boardSize);}else if(a.placingMineMode&&a.zoomField==1&&a.match&&a.match->playerTurn()&&a.match->playerMinesAvailable()>0){if(a.match->placePlayerMine({a.row,a.col})){if(a.networkGame&&a.socket){std::string error;const std::string payload="{\"r\":"+std::to_string(a.row)+",\"c\":"+std::to_string(a.col)+"}";a.socket->emit("place_mine",payload,error);}naval_audio::play(naval_audio::Sound::Mine,-0.75f);if(a.match->playerMinesAvailable()==0){a.placingMineMode=false;refreshHeldZoom(a);}}else a.notice="НЕЛЬЗЯ УСТАНОВИТЬ МИНУ В ЭТУ КЛЕТКУ";}else if(a.zoomField!=1)playerFire(a);}if(b==SDL_CONTROLLER_BUTTON_B){if(a.match&&a.match->playerTurn()&&a.match->playerMinesAvailable()>0){a.placingMineMode=!a.placingMineMode;if(a.placingMineMode){for(int r=0;r<a.match->size();++r){bool found=false;for(int c=0;c<a.match->size();++c)if(a.match->canPlacePlayerMine({r,c})){a.row=r;a.col=c;found=true;break;}if(found)break;}}refreshHeldZoom(a);a.notice=a.placingMineMode?"ВЫБЕРИТЕ КЛЕТКУ НА СВОЁМ ПОЛЕ":"";}}
}
void touch(App&a,const SDL_TouchFingerEvent&t){
 int x=static_cast<int>(t.x*W),y=static_cast<int>(t.y*H);
 if(!a.battle){
  if(a.menuPage==8){if(x<500&&y>470)menuBack(a);else if(x>500&&y>470)refreshLeaderboard(a);return;}
  if(a.menuPage==6){
   if(x>=175&&x<799&&y>=250&&y<366){int col=std::clamp((x-175)/78,0,7),row=std::clamp((y-250)/68,0,1);a.roomKey=row*8+col;a.roomCodeInput.push_back(a.roomKey<10?static_cast<char>('0'+a.roomKey):static_cast<char>('A'+a.roomKey-10));if(a.roomCodeInput.size()>6)a.roomCodeInput.resize(6);return;}
   if(y>=380&&y<=420&&x>=175&&x<295){if(!a.roomCodeInput.empty())a.roomCodeInput.pop_back();return;}
   if(y>=380&&y<=420&&x>=310&&x<460){a.roomCodeInput.clear();return;}
   if(y>=380&&y<=420&&x>=620&&x<800)x=700,y=480;
   if(x>=520&&y>470){
    if(a.roomCodeInput.size()!=6){a.notice="КОД ДОЛЖЕН СОДЕРЖАТЬ 6 СИМВОЛОВ";return;}
    a.socket=std::make_unique<naval_net::SocketIoClient>();std::string error;
    if(!a.socket->connect(a.sessionCookie,error)){a.notice="СОЕДИНЕНИЕ: "+error;a.socket.reset();return;}
    a.networkGame=true;a.networkHost=false;a.networkReadySent=false;
    const std::string payload="{\"code\":\""+a.roomCodeInput+"\"}";
    if(!a.socket->emit("join_room",payload,error)){a.notice="НЕ УДАЛОСЬ ПОДКЛЮЧИТЬСЯ: "+error;a.socket->disconnect();a.socket.reset();a.networkGame=false;return;}
    a.networkStatus="ПОДКЛЮЧАЕМСЯ К КОМНАТЕ...";return;
   }
   if(x<500&&y>470){menuBack(a);return;}
   return;
  }
  if(a.menuPage==7){if(x<500&&y>470)menuBack(a);return;}
  if(a.menuPage==4){
   if(a.authMode==2){if(x>=595&&x<=900&&y>=330&&y<=405)submitAuth(a);else if(x<500&&y>470)menuBack(a);return;}
   if(x>=65&&x<525&&y>=160&&y<392){
    a.authKey=std::clamp((y-160)/58,0,3)*10+std::clamp((x-65)/46,0,9);
    authKeyPress(a);return;
   }
   if(x>=595&&x<=890&&y>=214&&y<=253){a.authFocus=0;return;}
   if(x>=595&&x<=890&&y>=289&&y<=328){a.authFocus=1;return;}
   if(x>=595&&x<=890&&y>=355&&y<=400){submitAuth(a);return;}
   if(x>=595&&x<=890&&y>=135&&y<=185){a.authMode=1-a.authMode;return;}
   if(x<500&&y>470)menuBack(a);
   return;
  }
  if(a.menuPage==3&&a.menu==0&&x>=250&&x<=435&&y>=195&&y<=230)a.volume=std::clamp((x-260)*100/160,0,100);else if(a.menuPage==0&&a.authenticated&&a.serverOnline&&x>=55&&x<=500&&y>=166&&y<466){a.menu=std::clamp((y-166)/60,0,4);menuConfirm(a);}else if(x>=55&&x<=500&&y>=180&&y<183+((a.menuPage==0||a.menuPage==5)?4:3)*72){a.menu=std::clamp((y-183)/72,0,(a.menuPage==0?3:2));menuConfirm(a);}else if(x<500&&y>470)menuBack(a);
  return;
 }
 if(!a.match)return;
 if(a.placing){
  int cell=a.boardSize==15?22:31,ox=(W-a.boardSize*cell)/2,oy=125;
  if(x>=ox&&x<ox+a.boardSize*cell&&y>=oy&&y<oy+a.boardSize*cell){
   a.col=(x-ox)/cell;a.row=(y-oy)/cell;
   if(a.match->placePlayerShip({a.row,a.col},a.placementHorizontal))finishPlacement(a);
  }
  return;
 }
 if(a.confirmExit||a.match->over()||!a.match->playerTurn())return;
 const std::array<bool,2> touchOrder=a.zoomBlend>0.0f?std::array<bool,2>{false,true}:std::array<bool,2>{true,false};
 for(bool own : touchOrder){
  const FieldView v=fieldView(a,own);const int cell=std::max(8,static_cast<int>(std::lround(v.cell)));
  const int ox=static_cast<int>(std::lround(v.x)),oy=static_cast<int>(std::lround(v.y));
  const int extent=a.boardSize*cell;
  if(x<ox||x>=ox+extent||y<oy||y>=oy+extent)continue;
  a.col=std::clamp((x-ox)/cell,0,a.boardSize-1);a.row=std::clamp((y-oy)/cell,0,a.boardSize-1);
  if(own){
   if(a.placingMineMode&&a.match->playerMinesAvailable()>0){
    if(a.match->placePlayerMine({a.row,a.col})){if(a.networkGame&&a.socket){std::string error;const std::string payload="{\"r\":"+std::to_string(a.row)+",\"c\":"+std::to_string(a.col)+"}";a.socket->emit("place_mine",payload,error);}naval_audio::play(naval_audio::Sound::Mine,-0.75f);if(a.match->playerMinesAvailable()==0){a.placingMineMode=false;refreshHeldZoom(a);}}
    else a.notice="НЕЛЬЗЯ УСТАНОВИТЬ МИНУ В ЭТУ КЛЕТКУ";
   }
  }else playerFire(a);
  return;
 }
}
void analog(App&a,SDL_GameController*c){if(!c)return;Sint16 x=SDL_GameControllerGetAxis(c,SDL_CONTROLLER_AXIS_LEFTX),y=SDL_GameControllerGetAxis(c,SDL_CONTROLLER_AXIS_LEFTY);int dx=0,dy=0;const int ax=std::abs(static_cast<int>(x)),ay=std::abs(static_cast<int>(y));if(std::max(ax,ay)>=14500){if(ax>ay)dx=x<0?-1:1;else dy=y<0?-1:1;}if(dx||dy){a.analogActive=true;if(dx!=a.moveDx||dy!=a.moveDy)setMoveDirection(a,dx,dy,true);}else if(a.analogActive){a.analogActive=false;a.moveDx=0;a.moveDy=0;a.moveRepeating=false;}}
void keyDown(App&a,SDL_Renderer*r,SDL_Keycode k){switch(k){case SDLK_UP:setMoveDirection(a,0,-1,true);break;case SDLK_DOWN:setMoveDirection(a,0,1,true);break;case SDLK_LEFT:setMoveDirection(a,-1,0,true);break;case SDLK_RIGHT:setMoveDirection(a,1,0,true);break;case SDLK_RETURN:case SDLK_SPACE:button(a,r,SDL_CONTROLLER_BUTTON_A);break;case SDLK_ESCAPE:button(a,r,SDL_CONTROLLER_BUTTON_B);break;default:break;}}
void keyUp(App&a,SDL_Keycode k){if((k==SDLK_UP&&a.moveDy==-1)||(k==SDLK_DOWN&&a.moveDy==1)||(k==SDLK_LEFT&&a.moveDx==-1)||(k==SDLK_RIGHT&&a.moveDx==1)){a.moveDx=0;a.moveDy=0;a.moveRepeating=false;}}
void updateAI(App&a){if(a.networkGame||!a.match||a.match->over()||a.match->playerTurn()||SDL_GetTicks()<a.nextAi)return;naval::Cell target=a.match->chooseAiTarget();if(target.row<0)return;auto result=a.match->aiShoot(target);if(result.valid){a.fxRow=target.row;a.fxCol=target.col;a.fxOnEnemy=false;a.fxHit=result.hit;a.fxSunk=result.sunk;a.fxStarted=SDL_GetTicks();naval_audio::play(result.gameOver?naval_audio::Sound::Lose:(result.mineTriggered?naval_audio::Sound::Mine:(result.sunk?naval_audio::Sound::Sunk:(result.hit?naval_audio::Sound::Hit:naval_audio::Sound::Miss))),-0.75f);}a.nextAi=SDL_GetTicks()+1000;}
}
int main(int,char**){SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"2");SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS,"0");if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER|SDL_INIT_EVENTS|SDL_INIT_AUDIO)!=0){std::fprintf(stderr,"SDL_Init: %s\n",SDL_GetError());return 1;}sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK,SCE_TOUCH_SAMPLING_STATE_STOP);if(TTF_Init()!=0){std::fprintf(stderr,"TTF_Init: %s\n",TTF_GetError());SDL_Quit();return 1;}font=TTF_OpenFont("app0:assets/DejaVuSans.ttf",18);fontBold=TTF_OpenFont("app0:assets/DejaVuSans.ttf",18);if(!font||!fontBold){std::fprintf(stderr,"Font load failed: %s\n",TTF_GetError());if(font)TTF_CloseFont(font);if(fontBold)TTF_CloseFont(fontBold);TTF_Quit();SDL_Quit();return 1;}naval_audio::init();TTF_SetFontHinting(font,TTF_HINTING_LIGHT);TTF_SetFontHinting(fontBold,TTF_HINTING_LIGHT);TTF_SetFontStyle(fontBold,TTF_STYLE_BOLD);SDL_Window*w=SDL_CreateWindow("Naval Strike Vita",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,W,H,SDL_WINDOW_SHOWN);if(!w){std::fprintf(stderr,"Window: %s\n",SDL_GetError());TTF_CloseFont(font);TTF_CloseFont(fontBold);TTF_Quit();SDL_Quit();return 1;}SDL_Renderer*r=SDL_CreateRenderer(w,-1,SDL_RENDERER_ACCELERATED);if(!r)r=SDL_CreateRenderer(w,-1,SDL_RENDERER_SOFTWARE);if(!r){SDL_DestroyWindow(w);TTF_CloseFont(font);TTF_CloseFont(fontBold);TTF_Quit();SDL_Quit();return 1;}SDL_GameController*c=nullptr;for(int i=0;i<SDL_NumJoysticks();++i)if(SDL_IsGameController(i)&&(c=SDL_GameControllerOpen(i)))break;createBackgroundTexture(r);App a;naval_storage::Settings savedSettings;naval_storage::load(savedSettings);a.volume=savedSettings.volume;a.language=savedSettings.language;a.offlineNickname=savedSettings.offlineNickname;a.sessionCookie=savedSettings.sessionCookie;int lastSavedVolume=a.volume;while(a.running){naval_audio::setVolume(a.volume/100.0f*2.0f);SDL_Event e;while(SDL_PollEvent(&e)){if(e.type==SDL_QUIT)a.running=false;if(e.type==SDL_CONTROLLERBUTTONDOWN)button(a,r,static_cast<SDL_GameControllerButton>(e.cbutton.button));if(e.type==SDL_CONTROLLERBUTTONUP){auto b=static_cast<SDL_GameControllerButton>(e.cbutton.button);if(b==SDL_CONTROLLER_BUTTON_LEFTSHOULDER){a.leftShoulderHeld=false;refreshHeldZoom(a);}if(b==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER){a.rightShoulderHeld=false;refreshHeldZoom(a);}if((b==SDL_CONTROLLER_BUTTON_DPAD_UP&&a.moveDy==-1)||(b==SDL_CONTROLLER_BUTTON_DPAD_DOWN&&a.moveDy==1)||(b==SDL_CONTROLLER_BUTTON_DPAD_LEFT&&a.moveDx==-1)||(b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT&&a.moveDx==1)){a.moveDx=0;a.moveDy=0;a.moveRepeating=false;}}if(e.type==SDL_KEYDOWN&&e.key.repeat==0)keyDown(a,r,e.key.keysym.sym);if(e.type==SDL_KEYUP)keyUp(a,e.key.keysym.sym);if(e.type==SDL_FINGERDOWN)touch(a,e.tfinger);if(e.type==SDL_CONTROLLERDEVICEADDED&&!c&&SDL_IsGameController(e.cdevice.which))c=SDL_GameControllerOpen(e.cdevice.which);if(e.type==SDL_CONTROLLERDEVICEREMOVED&&c&&e.cdevice.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c))){SDL_GameControllerClose(c);c=nullptr;}}if(a.zoomReturnAt&&SDL_GetTicks()>=a.zoomReturnAt){a.zoomReturnAt=0;setZoom(a,0);}
processApiResult(a);if(a.pendingShot&&SDL_GetTicks()-a.pendingShotAt>20000){a.pendingShot=false;a.pendingShotRow=-1;a.pendingShotCol=-1;a.networkActionPending=false;a.notice="СЕРВЕР НЕ ПОДТВЕРДИЛ ВЫСТРЕЛ. ПРОВЕРЬТЕ СОЕДИНЕНИЕ.";}if(a.volume!=lastSavedVolume){savedSettings.volume=a.volume;savedSettings.language=a.language;savedSettings.offlineNickname=a.offlineNickname;savedSettings.sessionCookie=a.sessionCookie;if(naval_storage::save(savedSettings))lastSavedVolume=a.volume;}processNetworkEvents(a);if(SDL_GetTicks()>=a.nextStatusCheck&&!a.battle&&a.menuPage!=4&&a.menuPage!=6&&a.menuPage!=7&&a.menuPage!=8)refreshPlayerStatus(a);if(!a.battle&&a.menuPage==0&&a.authenticated&&a.serverOnline&&SDL_GetTicks()>=a.nextLeaderboardCheck)refreshLeaderboard(a);analog(a,c);updateMovement(a);updateAI(a);if(a.battle&&a.match&&a.match->over()&&!a.gameOverSplashStarted){a.gameOverSplashStarted=true;a.gameOverSplashUntil=SDL_GetTicks()+5000;}updateZoomAnimation(a);if(a.battle){if(a.placing)drawPlacement(r,a);else board(r,a);}else menu(r,a);
if(a.confirmExit){roundRect(r,220,190,520,160,14,{5,24,43,248});outline(r,220,190,520,160,{0,180,214,255});text(r,270,218,"ВЫЙТИ В ГЛАВНОЕ МЕНЮ?",22,TEXT,true);text(r,270,264,"× — ДА     ○ — ОТМЕНА",16,CYAN,true);}
SDL_RenderPresent(r);SDL_Delay(16);}if(a.apiThread.joinable())a.apiThread.join();if(c)SDL_GameControllerClose(c);for(auto&i:cache)SDL_DestroyTexture(i.second);if(backgroundTexture)SDL_DestroyTexture(backgroundTexture);SDL_DestroyRenderer(r);SDL_DestroyWindow(w);TTF_CloseFont(font);TTF_CloseFont(fontBold);TTF_Quit();if(a.socket){a.socket->disconnect();a.socket.reset();}naval_audio::shutdown();naval_net::shutdown();savedSettings.volume=a.volume;savedSettings.language=a.language;savedSettings.offlineNickname=a.offlineNickname;savedSettings.sessionCookie=a.sessionCookie;naval_storage::save(savedSettings);SDL_Quit();return 0;}
