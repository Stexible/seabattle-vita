#include <SDL.h>
#include <SDL_ttf.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

namespace {
constexpr int W=960,H=544,N=10;
constexpr SDL_Color PANEL{8,25,48,255}, CYAN{0,212,255,255}, TEXT{222,240,250,255}, MUTED{105,143,170,255};
struct App { bool running=true,battle=false; int menu=0,row=4,col=4; std::array<std::array<int,N>,N> shots{}; Uint32 nextMove=0; };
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
void background(SDL_Renderer*r){for(int y=0;y<H;y+=4){float k=static_cast<float>(y)/H;rect(r,0,y,W,4,{static_cast<Uint8>(3+2*k),static_cast<Uint8>(12+8*k),static_cast<Uint8>(27+19*k),255});}for(int i=0;i<8;++i)line(r,0,330+i*27,W,288+i*27,{8,39,63,100});circle(r,790,90,115,{4,24,47,255});circle(r,790,90,112,{5,19,39,255});circle(r,790,90,109,{4,17,35,255});for(int i=0;i<5;++i)line(r,0,4+i,W,4+i,{0,static_cast<Uint8>(90+i*8),static_cast<Uint8>(125+i*8),255});}
void panel(SDL_Renderer*r,int x,int y,int w,int h){roundRect(r,x+2,y+5,w,h,13,{1,7,17,180});roundRect(r,x,y,w,h,13,PANEL);outline(r,x,y,w,h,{20,73,101,255});line(r,x+16,y+1,x+w-16,y+1,{26,110,139,255});}
void accent(SDL_Renderer*r,int x,int y,int w){roundRect(r,x,y,w,3,1,{0,118,157,255});roundRect(r,x,y,w/3,3,1,CYAN);}
void footer(SDL_Renderer*r,const char*l,const char*rr){rect(r,0,505,W,39,{2,8,19,255});line(r,0,505,W,505,{15,62,86,255});text(r,34,516,l,15,MUTED,true);text(r,700,516,rr,15,{145,188,207,255},true);}
void menu(SDL_Renderer*r,const App&a){background(r);text(r,58,42,"NAVAL STRIKE",37,TEXT,true);text(r,61,87,"ONLINE BATTLE ARENA  /  VITA EDITION",13,{66,190,216,255},true);accent(r,60,119,340);text(r,61,151,"COMMAND DECK",14,MUTED,true);const std::array<std::string,4> names{"LOCAL BATTLE","ONLINE MATCH","LEADERBOARD","SETTINGS"};const std::array<std::string,4> desc{"Practice and test the fleet","Connect to the battle arena","Records and player rankings","Controls and display options"};for(int i=0;i<4;++i){int y=185+i*70;bool sel=i==a.menu;roundRect(r,57,y,440,57,9,sel?SDL_Color{8,65,88,255}:SDL_Color{6,24,44,255});outline(r,57,y,440,57,sel?SDL_Color{0,180,214,255}:SDL_Color{17,53,76,255});if(sel){roundRect(r,57,y,5,57,2,CYAN);circle(r,88,y+28,5,CYAN);}else circle(r,88,y+28,4,{41,91,115,255});text(r,110,y+7,names[i],17,sel?TEXT:SDL_Color{150,181,198,255},true);text(r,110,y+32,desc[i],12,sel?SDL_Color{135,205,220,255}:MUTED);text(r,458,y+17,"0"+std::to_string(i+1),13,sel?CYAN:MUTED,true);}panel(r,548,155,354,282);text(r,578,184,"FLEET STATUS",14,{80,190,214,255},true);text(r,578,222,"READY FOR DEPLOYMENT",20,TEXT,true);accent(r,578,258,294);const std::array<std::string,3> info{"CLASSIC 10 x 10 GRID","EXTENDED 15 x 15 MODE","ONLINE CROSS-PLAY"};for(int i=0;i<3;++i){circle(r,587,296+i*38,4,i==0?CYAN:SDL_Color{40,111,139,255});text(r,603,287+i*38,info[i],13,{171,203,218,255},true);}roundRect(r,578,395,294,25,6,{7,51,69,255});text(r,591,400,"SYSTEM  /  INPUT DEVICE CONNECTED",10,{94,205,220,255},true);footer(r,"D-PAD  NAVIGATE     CROSS  SELECT","CIRCLE  EXIT");}
void board(SDL_Renderer*r,const App&a){
 background(r); text(r,32,22,"LOCAL BATTLE",23,TEXT,true); text(r,34,52,"FLEET OVERVIEW  /  TARGETING RANGE",11,MUTED,true);
 constexpr int cell=27,top=174,leftX=105,rightX=569;
 // Static visual fleet until real match state is connected.
 std::array<std::array<int,N>,N> own{};
 const auto ship=[&](int row,int col,int len){for(int i=0;i<len;++i)own[row][col+i]=1;};
 ship(0,0,4);ship(2,0,3);ship(4,0,3);ship(6,0,2);ship(6,4,2);ship(8,0,2);
 own[8][4]=1;own[8][6]=1;own[8][8]=1;own[9][4]=1;
 panel(r,28,91,440,386);panel(r,492,91,440,386);
 text(r,52,111,"MY FIELD",14,{90,203,220,255},true);text(r,516,111,"OPPONENT FIELD",14,{90,203,220,255},true);
 text(r,375,114,"10 x 10",10,MUTED,true);text(r,839,114,"10 x 10",10,MUTED,true);
 accent(r,52,139,392);accent(r,516,139,392);
 for(int c=0;c<N;++c){text(r,leftX+c*cell+8,151,std::string(1,'A'+c),10,MUTED,true);text(r,rightX+c*cell+8,151,std::string(1,'A'+c),10,MUTED,true);}
 for(int y=0;y<N;++y){
  text(r,leftX-19,top+y*cell+8,std::to_string(y+1),9,MUTED,true);text(r,rightX-19,top+y*cell+8,std::to_string(y+1),9,MUTED,true);
  for(int x=0;x<N;++x){
   int lx=leftX+x*cell,rx=rightX+x*cell,py=top+y*cell;bool selected=y==a.row&&x==a.col,ownShip=own[y][x]!=0;
   roundRect(r,lx+1,py+1,cell-2,cell-2,4,ownShip?SDL_Color{18,76,112,255}:SDL_Color{8,38,61,255});
   outline(r,lx+1,py+1,cell-2,cell-2,ownShip?SDL_Color{24,135,169,255}:SDL_Color{17,67,91,255});
   if(ownShip){roundRect(r,lx+6,py+6,cell-12,cell-12,3,{48,155,183,255});circle(r,lx+cell/2,py+cell/2,2,{166,235,242,255});}
   bool marked=a.shots[y][x]!=0;
   roundRect(r,rx+1,py+1,cell-2,cell-2,4,marked?SDL_Color{86,54,31,255}:SDL_Color{8,38,61,255});
   outline(r,rx+1,py+1,cell-2,cell-2,selected?CYAN:SDL_Color{17,67,91,255});
   if(marked){line(r,rx+7,py+7,rx+cell-7,py+cell-7,{255,186,92,255});line(r,rx+cell-7,py+7,rx+7,py+cell-7,{255,186,92,255});}
   if(selected){outline(r,rx,py,cell,cell,{100,236,255,255});circle(r,rx+cell/2,py+cell/2,2,{180,250,255,255});}
  }
 }
 text(r,52,456,"DEMO FLEET  /  PLACEHOLDER",10,{105,184,204,255},true);text(r,516,456,"TARGET  /  SELECT WITH D-PAD",10,{105,184,204,255},true);
 footer(r,"D-PAD  AIM AT OPPONENT     CROSS  FIRE","CIRCLE  MENU");
}
void move(App&a,int dx,int dy){a.col=std::clamp(a.col+dx,0,N-1);a.row=std::clamp(a.row+dy,0,N-1);}
void button(App&a,SDL_GameControllerButton b){if(!a.battle){if(b==SDL_CONTROLLER_BUTTON_DPAD_UP)a.menu=(a.menu+3)%4;if(b==SDL_CONTROLLER_BUTTON_DPAD_DOWN)a.menu=(a.menu+1)%4;if(b==SDL_CONTROLLER_BUTTON_A&&a.menu==0)a.battle=true;if(b==SDL_CONTROLLER_BUTTON_B)a.running=false;return;}if(b==SDL_CONTROLLER_BUTTON_DPAD_UP)move(a,0,-1);if(b==SDL_CONTROLLER_BUTTON_DPAD_DOWN)move(a,0,1);if(b==SDL_CONTROLLER_BUTTON_DPAD_LEFT)move(a,-1,0);if(b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)move(a,1,0);if(b==SDL_CONTROLLER_BUTTON_A)a.shots[a.row][a.col]^=1;if(b==SDL_CONTROLLER_BUTTON_B)a.battle=false;}
void touch(App&a,const SDL_TouchFingerEvent&t){
 int x=static_cast<int>(t.x*W),y=static_cast<int>(t.y*H);
 if(!a.battle){if(x>=55&&x<=500&&y>=180&&y<=465){a.menu=std::clamp((y-185)/70,0,3);if(a.menu==0)a.battle=true;}}
 else{constexpr int cell=27,ox=569,oy=174;if(x>=ox&&x<ox+N*cell&&y>=oy&&y<oy+N*cell){a.col=(x-ox)/cell;a.row=(y-oy)/cell;}}
}
void analog(App&a,SDL_GameController*c){if(!c)return;Sint16 x=SDL_GameControllerGetAxis(c,SDL_CONTROLLER_AXIS_LEFTX),y=SDL_GameControllerGetAxis(c,SDL_CONTROLLER_AXIS_LEFTY);if(std::abs(static_cast<int>(x))<16000&&std::abs(static_cast<int>(y))<16000)return;Uint32 now=SDL_GetTicks();if(now<a.nextMove)return;if(a.battle){if(std::abs(static_cast<int>(x))>std::abs(static_cast<int>(y)))move(a,x<0?-1:1,0);else move(a,0,y<0?-1:1);}else if(std::abs(static_cast<int>(y))>std::abs(static_cast<int>(x)))a.menu=(a.menu+(y<0?3:1))%4;a.nextMove=now+150;}
void key(App&a,SDL_Keycode k){switch(k){case SDLK_UP:button(a,SDL_CONTROLLER_BUTTON_DPAD_UP);break;case SDLK_DOWN:button(a,SDL_CONTROLLER_BUTTON_DPAD_DOWN);break;case SDLK_LEFT:button(a,SDL_CONTROLLER_BUTTON_DPAD_LEFT);break;case SDLK_RIGHT:button(a,SDL_CONTROLLER_BUTTON_DPAD_RIGHT);break;case SDLK_RETURN:case SDLK_SPACE:button(a,SDL_CONTROLLER_BUTTON_A);break;case SDLK_ESCAPE:button(a,SDL_CONTROLLER_BUTTON_B);break;default:break;}}
}
int main(int,char**){SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"2");SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS,"0");if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER|SDL_INIT_EVENTS)!=0){std::fprintf(stderr,"SDL_Init: %s\n",SDL_GetError());return 1;}if(TTF_Init()!=0){std::fprintf(stderr,"TTF_Init: %s\n",TTF_GetError());SDL_Quit();return 1;}font=TTF_OpenFont("app0:assets/DejaVuSans.ttf",18);fontBold=TTF_OpenFont("app0:assets/DejaVuSans.ttf",18);if(!font||!fontBold){std::fprintf(stderr,"Font load failed: %s\n",TTF_GetError());if(font)TTF_CloseFont(font);if(fontBold)TTF_CloseFont(fontBold);TTF_Quit();SDL_Quit();return 1;}TTF_SetFontHinting(font,TTF_HINTING_LIGHT);TTF_SetFontHinting(fontBold,TTF_HINTING_LIGHT);TTF_SetFontStyle(fontBold,TTF_STYLE_BOLD);SDL_Window*w=SDL_CreateWindow("Naval Strike Vita",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,W,H,SDL_WINDOW_SHOWN);if(!w){std::fprintf(stderr,"Window: %s\n",SDL_GetError());TTF_CloseFont(font);TTF_CloseFont(fontBold);TTF_Quit();SDL_Quit();return 1;}SDL_Renderer*r=SDL_CreateRenderer(w,-1,SDL_RENDERER_ACCELERATED);if(!r)r=SDL_CreateRenderer(w,-1,SDL_RENDERER_SOFTWARE);if(!r){SDL_DestroyWindow(w);TTF_CloseFont(font);TTF_CloseFont(fontBold);TTF_Quit();SDL_Quit();return 1;}SDL_GameController*c=nullptr;for(int i=0;i<SDL_NumJoysticks();++i)if(SDL_IsGameController(i)&&(c=SDL_GameControllerOpen(i)))break;App a;while(a.running){SDL_Event e;while(SDL_PollEvent(&e)){if(e.type==SDL_QUIT)a.running=false;if(e.type==SDL_CONTROLLERBUTTONDOWN)button(a,static_cast<SDL_GameControllerButton>(e.cbutton.button));if(e.type==SDL_KEYDOWN&&e.key.repeat==0)key(a,e.key.keysym.sym);if(e.type==SDL_FINGERDOWN)touch(a,e.tfinger);if(e.type==SDL_CONTROLLERDEVICEADDED&&!c&&SDL_IsGameController(e.cdevice.which))c=SDL_GameControllerOpen(e.cdevice.which);if(e.type==SDL_CONTROLLERDEVICEREMOVED&&c&&e.cdevice.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c))){SDL_GameControllerClose(c);c=nullptr;}}analog(a,c);if(a.battle)board(r,a);else menu(r,a);SDL_RenderPresent(r);SDL_Delay(16);}if(c)SDL_GameControllerClose(c);for(auto&i:cache)SDL_DestroyTexture(i.second);SDL_DestroyRenderer(r);SDL_DestroyWindow(w);TTF_CloseFont(font);TTF_CloseFont(fontBold);TTF_Quit();SDL_Quit();return 0;}