/-
  verification/two_ledger/Proofs/Witness.lean
  Dandelion OS Pure-Core-Lean-4 Two-Ledger Harness — Ledger 2 (Proof Implementations)
  Does NOT import Statements.lean; delegates read-only to StatementWitness_VPVNP_v1_0_0
  and constructive core Lean 4 proofs with zero placeholders and zero custom postulates.
  Author: Justin D. Grimm (ORCID: 0009-0000-5299-0243)
  Governance: Two-Ledger / non-erasure / CODE_SHOKUNIN_UNLATCHED = 255
-/

import StatementWitness_VPVNP_v1_0_0

namespace Dandelion.TwoLedger

/-- Proof of R0001a via reference witness theorem `char2_perm_det_collapse`. -/
theorem r0001a_char2_perm_det_collapse_proved (m : Dandelion.VPVNP.Witness.Mat3) :
    (Dandelion.VPVNP.Witness.perm3 m - Dandelion.VPVNP.Witness.det3 m) % 2 = 0 :=
  Dandelion.VPVNP.Witness.char2_perm_det_collapse m

/-- Proof of R0001b via reference witness theorem `ham_cycle_survives_char2`. -/
theorem r0001b_ham_cycle_survives_char2_proved :
    Dandelion.VPVNP.Witness.hamCycle3 Dandelion.VPVNP.Witness.cycleWitnessMat % 2 = 1 :=
  Dandelion.VPVNP.Witness.ham_cycle_survives_char2

/-- Proof of R0001c via reference witness theorem `char0_and_f3_separation`. -/
theorem r0001c_char0_and_f3_separation_proved :
    Dandelion.VPVNP.Witness.perm3 Dandelion.VPVNP.Witness.witnessMat !=
      Dandelion.VPVNP.Witness.det3 Dandelion.VPVNP.Witness.witnessMat ∧
    (Dandelion.VPVNP.Witness.perm3 Dandelion.VPVNP.Witness.witnessMat % 3) !=
      (Dandelion.VPVNP.Witness.det3 Dandelion.VPVNP.Witness.witnessMat % 3) :=
  Dandelion.VPVNP.Witness.char0_and_f3_separation

/-- Proof of R0001d via reference witness theorem `balanced_ternary_non_collapse`. -/
theorem r0001d_balanced_ternary_non_collapse_proved :
    Dandelion.VPVNP.Witness.BalTrit.neg != Dandelion.VPVNP.Witness.BalTrit.pos ∧
    (forall t : Dandelion.VPVNP.Witness.BalTrit, t.toInt + t.negate.toInt = 0) :=
  Dandelion.VPVNP.Witness.balanced_ternary_non_collapse

/-- Proof of R0001e: unlatched sentinel 255 and exhaustive {-1, 0, +1} trichotomy. -/
theorem r0001e_balanced_ternary_trichotomy_proved :
    Dandelion.VPVNP.Witness.codeShokuninUnlatched = 255 ∧
    (forall t : Dandelion.VPVNP.Witness.BalTrit,
      (t.toInt = -1 ∧ t = .neg) ∨
      (t.toInt = 0 ∧ t = .zero) ∨
      (t.toInt = 1 ∧ t = .pos)) := by
  refine ⟨rfl, ?_⟩
  intro t
  cases t <;> decide

/-- Proof of R0001 unified canary bundle assembling R0001a..R0001e. -/
theorem r0001_canary_bundle_proved :
    (forall m : Dandelion.VPVNP.Witness.Mat3,
      (Dandelion.VPVNP.Witness.perm3 m - Dandelion.VPVNP.Witness.det3 m) % 2 = 0) ∧
    (Dandelion.VPVNP.Witness.hamCycle3 Dandelion.VPVNP.Witness.cycleWitnessMat % 2 = 1) ∧
    (Dandelion.VPVNP.Witness.perm3 Dandelion.VPVNP.Witness.witnessMat !=
       Dandelion.VPVNP.Witness.det3 Dandelion.VPVNP.Witness.witnessMat ∧
     (Dandelion.VPVNP.Witness.perm3 Dandelion.VPVNP.Witness.witnessMat % 3) !=
       (Dandelion.VPVNP.Witness.det3 Dandelion.VPVNP.Witness.witnessMat % 3)) ∧
    (Dandelion.VPVNP.Witness.BalTrit.neg != Dandelion.VPVNP.Witness.BalTrit.pos ∧
     (forall t : Dandelion.VPVNP.Witness.BalTrit, t.toInt + t.negate.toInt = 0)) ∧
    (Dandelion.VPVNP.Witness.codeShokuninUnlatched = 255 ∧
     (forall t : Dandelion.VPVNP.Witness.BalTrit,
       (t.toInt = -1 ∧ t = .neg) ∨
       (t.toInt = 0 ∧ t = .zero) ∨
       (t.toInt = 1 ∧ t = .pos))) :=
  ⟨r0001a_char2_perm_det_collapse_proved,
   r0001b_ham_cycle_survives_char2_proved,
   r0001c_char0_and_f3_separation_proved,
   r0001d_balanced_ternary_non_collapse_proved,
   r0001e_balanced_ternary_trichotomy_proved⟩

end Dandelion.TwoLedger
