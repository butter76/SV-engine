// The format's rules (data/rulesets.ts). An onBegin writes the rule's line.

#pragma once

#include "../actions.hpp"

namespace sv {

SV_HANDLER(Rule, HPPercentageMod, onBegin) {
  SV_ADD(c, {part::text("rule"), part::text("HP Percentage Mod: HP is shown in percentages")});
  c.b.report_percentages = true;
  return relay::undefined;
}
SV_HANDLER(Rule, CancelMod, onBegin) {
  c.b.support_cancel = true;
  return relay::undefined;
}
SV_HANDLER(Rule, EndlessBattleClause, onBegin) {
  SV_ADD(c, {part::text("rule"), part::text("Endless Battle Clause: Forcing endless battles is banned")});
  return relay::undefined;
}
SV_HANDLER(Rule, SpeciesClause, onBegin) {
  SV_ADD(c, {part::text("rule"), part::text("Species Clause: Limit one of each Pokemon")});
  return relay::undefined;
}
SV_HANDLER(Rule, OHKOClause, onBegin) {
  SV_ADD(c, {part::text("rule"), part::text("OHKO Clause: OHKO moves are banned")});
  return relay::undefined;
}
SV_HANDLER(Rule, EvasionItemsClause, onBegin) {
  SV_ADD(c, {part::text("rule"), part::text("Evasion Items Clause: Evasion items are banned")});
  return relay::undefined;
}
SV_HANDLER(Rule, EvasionMovesClause, onBegin) {
  SV_ADD(c, {part::text("rule"), part::text("Evasion Moves Clause: Evasion moves are banned")});
  return relay::undefined;
}
SV_HANDLER(Rule, EvasionAbilitiesClause, onBegin) {
  SV_ADD(c, {part::text("rule"), part::text("Evasion Abilities Clause: Evasion abilities are banned")});
  return relay::undefined;
}
SV_HANDLER(Rule, SleepMovesClause, onBegin) {
  SV_ADD(c, {part::text("rule"), part::text("Sleep Moves Clause: Sleep-inducing moves are banned")});
  return relay::undefined;
}

// Team Preview. Its onBegin writes a line only under Tera Type Preview,
// which the format does not have.
SV_HANDLER(Rule, TeamPreview, onBegin) { return relay::undefined; }
SV_HANDLER(Rule, TeamPreview, onTeamPreview) {
  SV_ADD(c, {part::text("clearpoke")});
  for (uint8_t s = 0; s < 2; s++) {
    const Side& side = c.b.sides[s];
    for (int position = 0; position < side.size; position++) {
      const Ref r{s, index_at(side, position)};
      SV_ADD(c, {part::text("poke"), part::side(s), part::poke_details(c.b, r), part::text("")});
    }
  }
  make_request(c, RequestState::TeamPreview);
  return relay::undefined;
}

} // namespace sv
