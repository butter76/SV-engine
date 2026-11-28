// The format's rules (data/rulesets.ts). An onBegin writes the rule's line.

#pragma once

#include "../actions.hpp"

namespace sv {

#define SV_RULE_BEGIN(Ident, line)                 \
  SV_HANDLER(Rule, Ident, onBegin) {               \
    add(c, {part::text("rule"), part::text(line)}); \
    return relay::undefined;                       \
  }
SV_HANDLER(Rule, HPPercentageMod, onBegin) {
  add(c, {part::text("rule"), part::text("HP Percentage Mod: HP is shown in percentages")});
  c.b.report_percentages = true;
  return relay::undefined;
}
SV_HANDLER(Rule, CancelMod, onBegin) {
  c.b.support_cancel = true;
  return relay::undefined;
}
SV_RULE_BEGIN(EndlessBattleClause, "Endless Battle Clause: Forcing endless battles is banned")
SV_RULE_BEGIN(SpeciesClause, "Species Clause: Limit one of each Pokemon")
SV_RULE_BEGIN(OHKOClause, "OHKO Clause: OHKO moves are banned")
SV_RULE_BEGIN(EvasionItemsClause, "Evasion Items Clause: Evasion items are banned")
SV_RULE_BEGIN(EvasionMovesClause, "Evasion Moves Clause: Evasion moves are banned")
SV_RULE_BEGIN(EvasionAbilitiesClause, "Evasion Abilities Clause: Evasion abilities are banned")
SV_RULE_BEGIN(SleepMovesClause, "Sleep Moves Clause: Sleep-inducing moves are banned")
#undef SV_RULE_BEGIN

// Team Preview. Its onBegin writes a line only under Tera Type Preview,
// which the format does not have.
SV_HANDLER(Rule, TeamPreview, onBegin) { return relay::undefined; }
SV_HANDLER(Rule, TeamPreview, onTeamPreview) {
  add(c, {part::text("clearpoke")});
  for (uint8_t s = 0; s < 2; s++) {
    const Side& side = c.b.sides[s];
    for (int position = 0; position < side.size; position++) {
      const Ref r{s, index_at(side, position)};
      add(c, {part::text("poke"), part::side(s), part::poke_details(c.b, r), part::text("")});
    }
  }
  make_request(c, RequestState::TeamPreview);
  return relay::undefined;
}

} // namespace sv
