/* Homebrew mods (this fork, homebrew.h): the settings panel's Homebrew page (key 1, the tab after Ocarina; with a
   controller L1 / R1 to it). One switch per mod, in force at once and saved for the next start (homebrew-mods.txt next to
   controls.txt); a mod that is not in this session (an environment switch such as TOTK_FREECAM=0, its code not 1.4.3's)
   shows why instead of a switch. The free camera's minimap and world rows grey out while the free camera is off.
   Read by settings_game.h (Tears of the Kingdom 1.4.3, SETTINGS_HAS_HOMEBREW) before its settings_rows. */
#pragma once
#include "homebrew.h"

static NSString *homebrew_title(int mod) {
 switch(mod){
  case HOMEBREW_FREECAM:return settings_text("自由视角（0 键 / 触控板）","Free camera (key 0 / touchpad)");
  case HOMEBREW_FREECAM_MAP:return settings_text("小地图跟随自由视角","Minimap follows the free camera");
  case HOMEBREW_FREECAM_WORLD:return settings_text("世界围绕自由视角加载","World loads around the free camera");
  case HOMEBREW_CART_SURF:return settings_text("盾滑矿车、雪橇、冰不耗耐久","No shield wear surfing on carts, sleds, ice");
  case HOMEBREW_KOROK_MAP:return settings_text("地图显示全部呀哈哈（找到的打勾）","Every Korok on the map (found ones checked)");
  case HOMEBREW_KOROK_MINIMAP:return settings_text("小地图显示呀哈哈","Koroks on the minimap");
 }
 return @"?";
}
static void homebrew_settings_rows(NSMutableArray<TOTKSettingRow *> *rows) {
 NSUInteger first=rows.count;
 for(int i=0;i<HOMEBREW_MODS;i++){
  const int mod=i;
  if(runtime_homebrew_state(mod)<0){
   const char *why=runtime_homebrew_note(mod);
   [rows addObject:settings_fixed(homebrew_title(mod),[NSString stringWithFormat:@"%@: %s",settings_text("不可用","Not available"),why?why:"?"])];
   continue;
  }
  TOTKSettingRow *row=settings_row(homebrew_title(mod),nil,nil,^int{return runtime_homebrew_state(mod)>0;},^(int v){runtime_homebrew_set(mod,v);});
  if(mod==HOMEBREW_FREECAM_MAP||mod==HOMEBREW_FREECAM_WORLD)row.enabled=^BOOL{return runtime_homebrew_state(HOMEBREW_FREECAM)>0;};
  [rows addObject:row];
 }
 for(NSUInteger i=first;i<rows.count;i++)rows[i].page=SETTINGS_PAGE_HOMEBREW;
}
