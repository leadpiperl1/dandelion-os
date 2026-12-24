/-
  verification/two_ledger/Check/R0001.lean
  Dandelion OS Pure-Core-Lean-4 Two-Ledger Comparator Gate (Canary R0001)
  Verifies proposition-type identity between frozen Statements.lean declarations
  and Proofs/Witness.lean implementations via core Lean 4 `type_of%`, then prints
  kernel foundations for allowlist validation (`propext`, `Classical.choice`, `Quot.sound`).
  Author: Justin D. Grimm (ORCID: 0009-0000-5299-0243)
  Governance: Two-Ledger / non-erasure / CODE_SHOKUNIN_UNLATCHED = 255
-/

import Statements
import Proofs.Witness

example : type_of% @Dandelion.TwoLedger.r0001a_char2_perm_det_collapse :=
  @Dandelion.TwoLedger.r0001a_char2_perm_det_collapse_proved

example : type_of% @Dandelion.TwoLedger.r0001b_ham_cycle_survives_char2 :=
  @Dandelion.TwoLedger.r0001b_ham_cycle_survives_char2_proved

example : type_of% @Dandelion.TwoLedger.r0001c_char0_and_f3_separation :=
  @Dandelion.TwoLedger.r0001c_char0_and_f3_separation_proved

example : type_of% @Dandelion.TwoLedger.r0001d_balanced_ternary_non_collapse :=
  @Dandelion.TwoLedger.r0001d_balanced_ternary_non_collapse_proved

example : type_of% @Dandelion.TwoLedger.r0001e_balanced_ternary_trichotomy :=
  @Dandelion.TwoLedger.r0001e_balanced_ternary_trichotomy_proved

example : type_of% @Dandelion.TwoLedger.r0001_canary_bundle :=
  @Dandelion.TwoLedger.r0001_canary_bundle_proved

#print axioms Dandelion.TwoLedger.r0001a_char2_perm_det_collapse_proved
#print axioms Dandelion.TwoLedger.r0001b_ham_cycle_survives_char2_proved
#print axioms Dandelion.TwoLedger.r0001c_char0_and_f3_separation_proved
#print axioms Dandelion.TwoLedger.r0001d_balanced_ternary_non_collapse_proved
#print axioms Dandelion.TwoLedger.r0001e_balanced_ternary_trichotomy_proved
#print axioms Dandelion.TwoLedger.r0001_canary_bundle_proved
