/* Homebrew mods (this fork, homebrew.h): the settings panel's Homebrew page (key 1, the tab after Ocarina; with a
   controller L1 / R1 to it). Sections, each with its switches; a sub-setting ("↳") follows its parent and greys out
   while the parent is off. Every switch is in force at once and saved for the next start (homebrew-mods.txt next to
   controls.txt); a mod that is not in this session (an environment switch such as TOTK_FREECAM=0, its code not 1.4.3's,
   no button icon mod) shows why instead of a switch. The bow trigger's row greys out while upstream's DualSense bow
   trigger (Input page) is off. Read by settings_game.h (Tears of the Kingdom 1.4.3,
   SETTINGS_HAS_HOMEBREW) before its settings_rows. */
#pragma once
#include "homebrew.h"

static NSString *homebrew_title(int mod) {
 switch(mod){
  case HOMEBREW_FREECAM:return settings_text("自由视角（0 键 / 触控板）","Free camera (key 0 / touchpad)");
  case HOMEBREW_FREECAM_MAP:return settings_text("    ↳ 小地图跟随相机","    ↳ Minimap follows the camera");
  case HOMEBREW_FREECAM_WORLD:return settings_text("    ↳ 世界围绕相机加载","    ↳ World loads around the camera");
  case HOMEBREW_KOROK_MAP:return settings_text("地图显示全部呀哈哈（找到的打勾）","Every Korok on the map (found ones checked)");
  case HOMEBREW_KOROK_MINIMAP:return settings_text("    ↳ 小地图也显示","    ↳ On the minimap too");
  case HOMEBREW_CART_SURF:return settings_text("矿车、雪橇、冰盾滑不耗耐久","No shield wear surfing on carts, sleds, ice");
  case HOMEBREW_PS_PROMPTS:return settings_text("PlayStation 按键用图标模组的样子","PlayStation buttons as the icon mod draws them");
  case HOMEBREW_BOW_TRIGGER:return settings_text("拉弓时 R2 阻力逐渐增强（不回弹）","R2's bowstring builds up as Link draws (no kick)");
 }
 return @"?";
}
static TOTKSettingRow *homebrew_section(const char *zh, const char *en) {   /* a section's name across the row, not selectable */
 NSString *name=settings_text(zh,en);
 TOTKSettingRow *r=[TOTKSettingRow new];r.title=@"";r.text=^NSString *{return name;};r.fullWidthText=YES;r.enabled=^BOOL{return NO;};
 return r;
}
static TOTKSettingRow *homebrew_switch(int mod, int parent) {   /* parent: the switch this one follows, or -1 */
 if(runtime_homebrew_state(mod)<0){
  const char *why=runtime_homebrew_note(mod);
  return settings_fixed(homebrew_title(mod),[NSString stringWithFormat:@"%@: %s",settings_text("不可用","Not available"),why?why:"?"]);
 }
 TOTKSettingRow *row=settings_row(homebrew_title(mod),nil,nil,^int{return runtime_homebrew_state(mod)>0;},^(int v){runtime_homebrew_set(mod,v);});
 if(parent>=0)row.enabled=^BOOL{return runtime_homebrew_state(parent)>0;};
 return row;
}
static void homebrew_settings_rows(NSMutableArray<TOTKSettingRow *> *rows) {
 NSUInteger first=rows.count;
 [rows addObject:homebrew_section("自由视角","FREE CAMERA")];
 [rows addObject:homebrew_switch(HOMEBREW_FREECAM,-1)];
 [rows addObject:homebrew_switch(HOMEBREW_FREECAM_MAP,HOMEBREW_FREECAM)];
 [rows addObject:homebrew_switch(HOMEBREW_FREECAM_WORLD,HOMEBREW_FREECAM)];
 [rows addObject:homebrew_section("呀哈哈","KOROKS")];
 [rows addObject:homebrew_switch(HOMEBREW_KOROK_MAP,-1)];
 [rows addObject:homebrew_switch(HOMEBREW_KOROK_MINIMAP,HOMEBREW_KOROK_MAP)];
 [rows addObject:homebrew_section("盾滑","SHIELD SURFING")];
 [rows addObject:homebrew_switch(HOMEBREW_CART_SURF,-1)];
 [rows addObject:homebrew_section("按键提示（输入页的「按键提示」为自动或 PlayStation 时）","BUTTON PROMPTS (with Input › Button prompts on Auto or PlayStation)")];
 [rows addObject:homebrew_switch(HOMEBREW_PS_PROMPTS,-1)];
 [rows addObject:homebrew_section("DualSense（输入页的「DualSense 拉弓扳机」开启时）","DUALSENSE (with Input › DualSense bow trigger (R2) on)")];
 TOTKSettingRow *bow=homebrew_switch(HOMEBREW_BOW_TRIGGER,-1);
 if(runtime_homebrew_state(HOMEBREW_BOW_TRIGGER)>=0)bow.enabled=^BOOL{return runtime_triggers_available()&&runtime_triggers_choice()>0;};
 [rows addObject:bow];
 for(NSUInteger i=first;i<rows.count;i++)rows[i].page=SETTINGS_PAGE_HOMEBREW;
}
