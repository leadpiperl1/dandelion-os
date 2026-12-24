#!/usr/bin/env python3
"""
verification/two_ledger/verify_two_ledger.py
Pure Python 3 Standard-Library CI & Local Gate for the Dandelion OS Two-Ledger Lean 4 Harness.

Enforces:
  1. SHA-256 lock check against `two_ledger_manifest.json` (Statements, Proofs, Check, and
     read-only preservation of `verification/StatementWitness_VPVNP_v1_0_0.lean`).
  2. 0 value-level references (and 0 imports) to `Statements.lean` theorems inside `Proofs/`.
  3. 0 `sorry` / `sorryAx` outside `Statements.lean`.
  4. 0 `axiom `, `unsafe`, `native_decide`, `#eval`, `run_elab`, `IO.`, `System.` (plus FFI /
     dynlib / custom elaborator escape hatches) across all Lean 4 files.
  5. Complete `type_of%` + `#print axioms` pairing in `Check/R0001.lean` with 0 external deps.
  6. Optional isolated `$HOME/.cache` core `lean` kernel replay & `#print axioms` allowlist check
     whenever a `lean` binary is available on `PATH`, plus in-memory negative mutation self-tests.

Author: Justin D. Grimm (ORCID: 0009-0000-5299-0243)
Governance: 100% pure Python 3 stdlib, Two-Ledger / non-erasure, CODE_SHOKUNIN_UNLATCHED = 255
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import time
from typing import Dict, List, Set, Tuple

CODE_SHOKUNIN_UNLATCHED = 255
STANDARD_AXIOM_CAP: Set[str] = {"propext", "Classical.choice", "Quot.sound"}
ALLOWED_LOCAL_IMPORTS: Set[str] = {
    "StatementWitness_VPVNP_v1_0_0",
    "Statements",
    "Proofs.Witness",
}

FORBIDDEN_PATTERNS: Dict[str, re.Pattern[str]] = {
    "axiom ": re.compile(r"\baxiom\s+"),
    "unsafe": re.compile(r"\bunsafe\b"),
    "native_decide": re.compile(r"\bnative_decide\b"),
    "#eval": re.compile(r"#eval\b"),
    "run_elab": re.compile(r"\brun_elab\b"),
    "IO.": re.compile(r"\bIO\."),
    "System.": re.compile(r"\bSystem\."),
    "ffi_or_meta_escape": re.compile(
        r"(?:lean_load_dynlib|loadDynlib|--load-dynlib|"
        r"\b(?:run_meta|run_cmd|elab|elab_rules|macro|macro_rules|syntax|admit)\b|"
        r"@\[(?:extern|csimp|implemented_by)\b)"
    ),
}

SORRY_RE = re.compile(r"\b(?:sorry|sorryAx)\b")
DECL_RE = re.compile(
    r"^\s*(?:private\s+|protected\s+|noncomputable\s+)*"
    r"(?:theorem|lemma|def|abbrev|opaque|constant|instance)\s+"
    r"([A-Za-z_][A-Za-z0-9_']*)",
    re.M,
)
NAMESPACE_RE = re.compile(r"^\s*namespace\s+([A-Za-z0-9_.']+)", re.M)
IMPORT_RE = re.compile(r"^\s*import\s+([A-Za-z0-9_.']+)", re.M)


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def strip_lean_comments_and_strings(src: str) -> str:
    """
    Strip nested Lean 4 `/- ... -/` block comments, `-- ...` line comments, and string
    literals while preserving newlines 1-to-1. Raises ValueError on unclosed comments
    or string literals to prevent comment-smuggling attacks.
    """
    out: List[str] = []
    i, n = 0, len(src)
    depth = 0
    in_str = False
    while i < n:
        ch = src[i]
        nxt = src[i + 1] if i + 1 < n else ""
        if depth == 0 and not in_str:
            if ch == "/" and nxt == "-":
                depth = 1
                out.append("  ")
                i += 2
                continue
            if ch == "-" and nxt == "-":
                while i < n and src[i] != "\n":
                    out.append(" ")
                    i += 1
                continue
            if ch == '"':
                in_str = True
                out.append(" ")
                i += 1
                continue
            out.append(ch)
            i += 1
        elif in_str:
            if ch == "\\" and i + 1 < n:
                out.append("  ")
                i += 2
                continue
            if ch == "\n":
                raise ValueError("Unclosed string literal across newline")
            if ch == '"':
                in_str = False
            out.append(" ")
            i += 1
        else:
            if ch == "/" and nxt == "-":
                depth += 1
                out.append("  ")
                i += 2
            elif ch == "-" and nxt == "/":
                depth -= 1
                out.append("  ")
                i += 2
            else:
                out.append("\n" if ch == "\n" else " ")
                i += 1
    if depth != 0:
        raise ValueError(f"Unclosed Lean block comment (remaining depth={depth})")
    if in_str:
        raise ValueError("Unclosed Lean string literal at EOF")
    return "".join(out)


def scan_forbidden_tokens(rel_label: str, stripped_code: str) -> List[Dict[str, object]]:
    violations: List[Dict[str, object]] = []
    for lineno, line in enumerate(stripped_code.splitlines(), 1):
        for rule_name, rx in FORBIDDEN_PATTERNS.items():
            if rx.search(line):
                violations.append(
                    {"file": rel_label, "line": lineno, "rule": rule_name, "code": line.strip()}
                )
    return violations


def scan_sorry_tokens(rel_label: str, stripped_code: str) -> List[Dict[str, object]]:
    hits: List[Dict[str, object]] = []
    for lineno, line in enumerate(stripped_code.splitlines(), 1):
        if SORRY_RE.search(line):
            hits.append({"file": rel_label, "line": lineno, "code": line.strip()})
    return hits


def scan_proof_isolation(
    proof_label: str, stripped_proof: str, statement_decls: List[str]
) -> List[Dict[str, object]]:
    violations: List[Dict[str, object]] = []
    for imp in IMPORT_RE.findall(stripped_proof):
        if imp == "Statements" or imp.endswith(".Statements") or "Statements" in imp.split("."):
            violations.append(
                {
                    "file": proof_label,
                    "line": 1,
                    "rule": "forbidden_statements_import",
                    "detail": f"Proofs module must not import {imp}",
                }
            )
    for lineno, line in enumerate(stripped_proof.splitlines(), 1):
        for decl in statement_decls:
            if re.search(rf"\b{re.escape(decl)}\b(?!_proved\b)", line):
                violations.append(
                    {
                        "file": proof_label,
                        "line": lineno,
                        "rule": "statement_value_reference_in_proof",
                        "declaration": decl,
                        "code": line.strip(),
                    }
                )
    return violations


def run_negative_self_tests(statement_decls: List[str]) -> Dict[str, bool]:
    """Verify in memory (0 disk writes) that every static detector catches injected defects."""
    sample_stmt = statement_decls[0]
    results: Dict[str, bool] = {}

    # 1. sorry outside Statements.lean must be flagged
    s_hits = scan_sorry_tokens(
        "synthetic/Proofs/Bad.lean",
        strip_lean_comments_and_strings("theorem bad : True := sorry\n"),
    )
    results["catches_sorry_outside_statements"] = len(s_hits) == 1

    # 2. Value-level reference to Statements theorem inside Proofs/ must be flagged
    ref_hits = scan_proof_isolation(
        "synthetic/Proofs/Leak.lean",
        strip_lean_comments_and_strings(f"theorem leak_proved : True := by have _ := {sample_stmt}; trivial\n"),
        statement_decls,
    )
    results["catches_statement_ref_in_proofs"] = len(ref_hits) == 1

    # 3. Direct `import Statements` inside Proofs/ must be flagged
    imp_hits = scan_proof_isolation(
        "synthetic/Proofs/ImportLeak.lean",
        strip_lean_comments_and_strings("import Statements\ntheorem ok_proved : True := trivial\n"),
        statement_decls,
    )
    results["catches_statements_import_in_proofs"] = len(imp_hits) == 1

    # 4. Each required banned vector must be flagged in code (and ignored inside comments)
    probes = [
        "axiom bad_ax : False",
        "unsafe def bad_u : Nat := 0",
        "theorem bad_nd : 1 = 1 := by native_decide",
        "#eval 1 + 1",
        "run_elab pure ()",
        "def bad_io : IO.Error := sorry",
        "def bad_sys := System.FilePath.mk \"x\"",
    ]
    caught_all_probes = True
    for p in probes:
        if not scan_forbidden_tokens("synthetic/Probe.lean", strip_lean_comments_and_strings(p)):
            caught_all_probes = False
    comment_clean = (
        len(
            scan_forbidden_tokens(
                "synthetic/CommentOnly.lean",
                strip_lean_comments_and_strings("/- axiom unsafe native_decide #eval run_elab IO. System. -/\n"),
            )
        )
        == 0
    )
    results["catches_all_7_forbidden_tokens_and_ignores_comments"] = caught_all_probes and comment_clean

    # 5. Unclosed block comment smuggling must raise ValueError
    unclosed_caught = False
    try:
        strip_lean_comments_and_strings("/- unclosed comment axiom cheat : False")
    except ValueError:
        unclosed_caught = True
    results["catches_unclosed_comment_smuggling"] = unclosed_caught

    return results


def parse_printed_axioms(stdout: str) -> Dict[str, List[str]]:
    """Parse Lean 4 `#print axioms` output lines into {decl_name: [axiom, ...]}."""
    parsed: Dict[str, List[str]] = {}
    no_ax_re = re.compile(r"^'([^']+)'\s+does not depend on any axioms\s*$")
    dep_ax_re = re.compile(r"^'([^']+)'\s+depends on axioms:\s*\[([^\]]*)\]\s*$")
    for raw_line in stdout.splitlines():
        line = raw_line.strip()
        m0 = no_ax_re.match(line)
        if m0:
            parsed[m0.group(1)] = []
            continue
        m1 = dep_ax_re.match(line)
        if m1:
            axs = [a.strip() for a in m1.group(2).split(",") if a.strip()]
            parsed[m1.group(1)] = axs
    return parsed


def run_optional_lean_kernel_check(
    lean_bin: str,
    repo_root: pathlib.Path,
    manifest: Dict[str, object],
) -> Dict[str, object]:
    """
    Compile the 4 pure-core Lean 4 modules into an isolated `$HOME/.cache` directory
    (writing 0 `.olean` files to the repository) and audit `#print axioms` output.
    """
    cache_dir = pathlib.Path.home() / ".cache" / "dandelion_two_ledger_lean"
    if cache_dir.exists():
        shutil.rmtree(cache_dir)
    (cache_dir / "Proofs").mkdir(parents=True, exist_ok=True)
    (cache_dir / "Check").mkdir(parents=True, exist_ok=True)

    env = dict(os.environ)
    env["LEAN_PATH"] = str(cache_dir)

    compile_plan: List[Tuple[pathlib.Path, pathlib.Path]] = [
        (
            repo_root / str(manifest["reference_witness_file"]),
            cache_dir / "StatementWitness_VPVNP_v1_0_0.olean",
        ),
        (
            repo_root / str(manifest["statement_file"]),
            cache_dir / "Statements.olean",
        ),
        (
            repo_root / str(manifest["proof_file"]),
            cache_dir / "Proofs" / "Witness.olean",
        ),
        (
            repo_root / str(manifest["check_file"]),
            cache_dir / "Check" / "R0001.olean",
        ),
    ]

    t0 = time.perf_counter()
    steps_out: List[Dict[str, object]] = []
    check_stdout = ""
    for src_path, olean_path in compile_plan:
        proc = subprocess.run(
            [lean_bin, "-o", str(olean_path), str(src_path)],
            env=env,
            capture_output=True,
            text=True,
            check=False,
        )
        rel_src = src_path.relative_to(repo_root).as_posix()
        steps_out.append(
            {
                "file": rel_src,
                "returncode": proc.returncode,
                "stdout": proc.stdout.strip(),
                "stderr": proc.stderr.strip(),
            }
        )
        if proc.returncode != 0:
            return {
                "executed": True,
                "passed": False,
                "lean_bin": lean_bin,
                "wall_ms": round((time.perf_counter() - t0) * 1000.0, 2),
                "steps": steps_out,
                "error": f"Lean kernel compilation failed on {rel_src} (exit {proc.returncode})",
            }
        if rel_src == str(manifest["check_file"]):
            check_stdout = proc.stdout

    wall_ms = round((time.perf_counter() - t0) * 1000.0, 2)
    allowlist = set(manifest["axioms"])  # type: ignore[arg-type]
    printed = parse_printed_axioms(check_stdout)
    disallowed: Dict[str, List[str]] = {}
    for decl, axs in printed.items():
        bad = [a for a in axs if a not in allowlist or a == "sorryAx"]
        if bad:
            disallowed[decl] = bad

    passed = (len(printed) > 0) and (len(disallowed) == 0)
    return {
        "executed": True,
        "passed": passed,
        "lean_bin": lean_bin,
        "wall_ms": wall_ms,
        "printed_axioms": printed,
        "disallowed_axioms": disallowed,
        "steps": steps_out,
    }


def main() -> int:
    t0 = time.perf_counter()
    here = pathlib.Path(__file__).resolve().parent
    default_repo_root = here.parent.parent

    parser = argparse.ArgumentParser(
        description="Dandelion OS Two-Ledger Pure-Core-Lean-4 Static & SHA-256 Lock Verifier"
    )
    parser.add_argument(
        "--repo-root",
        type=pathlib.Path,
        default=default_repo_root,
        help="Path to dandelion-os repository root",
    )
    parser.add_argument(
        "--manifest",
        type=pathlib.Path,
        default=here / "two_ledger_manifest.json",
        help="Path to two_ledger_manifest.json",
    )
    parser.add_argument(
        "--lean-bin",
        type=str,
        default=None,
        help="Optional explicit path to `lean` binary (auto-detected on PATH otherwise)",
    )
    parser.add_argument(
        "--require-lean",
        action="store_true",
        help="Fail if no `lean` binary is installed on the host",
    )
    parser.add_argument(
        "--json-out",
        type=pathlib.Path,
        default=None,
        help="Optional path to write JSON receipt (e.g. inside $HOME/.cache)",
    )
    args = parser.parse_args()

    repo_root = args.repo_root.resolve()
    manifest_path = args.manifest.resolve()
    errors: List[str] = []

    if not manifest_path.exists():
        print(json.dumps({"passed": False, "error": f"Missing manifest: {manifest_path}"}), file=sys.stderr)
        return 1

    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    manifest_sha256 = sha256_bytes(manifest_path.read_bytes())

    # ------------------------------------------------------------------
    # Gate 1: Manifest Schema, Non-Erasure Fields & SHA-256 Lock Check
    # ------------------------------------------------------------------
    required_keys = [
        "statement_file",
        "statement_sha256",
        "proof_file",
        "proof_sha256",
        "check_file",
        "check_sha256",
        "reference_witness_file",
        "reference_witness_sha256",
        "axioms",
        "claims_lean_contradicts",
        "text_changed_by_us",
        "results",
    ]
    missing_keys = [k for k in required_keys if k not in manifest]
    if missing_keys:
        errors.append(f"Manifest missing required keys: {missing_keys}")

    axioms_allowlist = set(manifest.get("axioms", []))
    if not axioms_allowlist.issubset(STANDARD_AXIOM_CAP) or "sorryAx" in axioms_allowlist:
        errors.append(
            f"Manifest axioms {sorted(axioms_allowlist)} exceed standard Lean 4 kernel axioms {sorted(STANDARD_AXIOM_CAP)}"
        )
    if not isinstance(manifest.get("claims_lean_contradicts"), list):
        errors.append("Manifest `claims_lean_contradicts` must be a list")
    if not isinstance(manifest.get("text_changed_by_us"), str):
        errors.append("Manifest `text_changed_by_us` must be a string")

    locked_files = [
        ("statement", manifest["statement_file"], manifest["statement_sha256"]),
        ("proof", manifest["proof_file"], manifest["proof_sha256"]),
        ("check", manifest["check_file"], manifest["check_sha256"]),
        ("reference_witness", manifest["reference_witness_file"], manifest["reference_witness_sha256"]),
    ]
    sha256_checks: Dict[str, Dict[str, object]] = {}
    for role, rel_path, expected_hash in locked_files:
        fpath = repo_root / rel_path
        if not fpath.exists():
            errors.append(f"Missing locked {role} file: {rel_path}")
            sha256_checks[role] = {"file": rel_path, "present": False, "match": False}
            continue
        actual_hash = sha256_bytes(fpath.read_bytes())
        matched = actual_hash == expected_hash
        sha256_checks[role] = {
            "file": rel_path,
            "present": True,
            "expected_sha256": expected_hash,
            "actual_sha256": actual_hash,
            "size_bytes": fpath.stat().st_size,
            "match": matched,
        }
        if not matched:
            errors.append(
                f"SHA-256 lock mismatch on {rel_path}: expected {expected_hash}, got {actual_hash}"
            )

    if errors:
        print(json.dumps({"passed": False, "errors": errors, "sha256_checks": sha256_checks}, indent=2))
        return 1

    # Discover all Lean files under verification/two_ledger/ + reference witness
    two_ledger_dir = manifest_path.parent
    stmt_path = repo_root / manifest["statement_file"]
    ref_witness_path = repo_root / manifest["reference_witness_file"]
    proof_files = sorted((two_ledger_dir / "Proofs").rglob("*.lean"))
    check_files = sorted((two_ledger_dir / "Check").rglob("*.lean"))
    all_lean_files = [ref_witness_path, stmt_path] + proof_files + check_files

    # ------------------------------------------------------------------
    # Gate 2: Comment/String-Stripped Forbidden Token & `sorry` Boundary
    # ------------------------------------------------------------------
    stripped_map: Dict[pathlib.Path, str] = {}
    forbidden_violations: List[Dict[str, object]] = []
    illegal_sorry_hits: List[Dict[str, object]] = []
    statement_sorry_hits: List[Dict[str, object]] = []
    external_import_violations: List[Dict[str, object]] = []

    for fpath in all_lean_files:
        rel_label = fpath.relative_to(repo_root).as_posix()
        raw_src = fpath.read_text(encoding="utf-8")
        try:
            stripped = strip_lean_comments_and_strings(raw_src)
        except ValueError as exc:
            errors.append(f"{rel_label}: {exc}")
            continue
        stripped_map[fpath] = stripped

        forbidden_violations.extend(scan_forbidden_tokens(rel_label, stripped))

        for imp in IMPORT_RE.findall(stripped):
            if imp not in ALLOWED_LOCAL_IMPORTS:
                external_import_violations.append({"file": rel_label, "import": imp})

        s_hits = scan_sorry_tokens(rel_label, stripped)
        if fpath.resolve() == stmt_path.resolve():
            statement_sorry_hits.extend(s_hits)
        else:
            illegal_sorry_hits.extend(s_hits)

    if forbidden_violations:
        errors.append(f"Forbidden token violations: {forbidden_violations}")
    if external_import_violations:
        errors.append(f"Non-core / external import violations: {external_import_violations}")
    if illegal_sorry_hits:
        errors.append(f"Illegal `sorry` outside Statements.lean: {illegal_sorry_hits}")

    # ------------------------------------------------------------------
    # Gate 3: 0 Value-Level References to Statements.lean inside Proofs/
    # ------------------------------------------------------------------
    stmt_stripped = stripped_map.get(stmt_path, "")
    statement_decls = DECL_RE.findall(stmt_stripped)
    if not statement_decls:
        errors.append("Statements.lean declares 0 theorems/definitions")
    if len(statement_sorry_hits) != len(statement_decls):
        errors.append(
            f"Statements.lean declaration count ({len(statement_decls)}) != intentional sorry count ({len(statement_sorry_hits)})"
        )

    proof_isolation_violations: List[Dict[str, object]] = []
    proof_decls: Set[str] = set()
    for pf in proof_files:
        pf_label = pf.relative_to(repo_root).as_posix()
        pf_stripped = stripped_map[pf]
        proof_isolation_violations.extend(
            scan_proof_isolation(pf_label, pf_stripped, statement_decls)
        )
        proof_decls.update(DECL_RE.findall(pf_stripped))

    if proof_isolation_violations:
        errors.append(f"Proofs/ Two-Ledger isolation violations: {proof_isolation_violations}")

    # ------------------------------------------------------------------
    # Gate 4: Comparator `type_of%` + `#print axioms` Coverage in Check/
    # ------------------------------------------------------------------
    ns_matches = NAMESPACE_RE.findall(stmt_stripped)
    ns_prefix = (ns_matches[0] + ".") if ns_matches else ""
    combined_checks = "\n".join(stripped_map[cf] for cf in check_files)
    missing_pairings: List[str] = []

    for s_decl in statement_decls:
        p_decl = f"{s_decl}_proved"
        if p_decl not in proof_decls:
            missing_pairings.append(f"Missing proof declaration `{p_decl}` in Proofs/")
        qual_s = f"{ns_prefix}{s_decl}"
        qual_p = f"{ns_prefix}{p_decl}"
        type_eq_pat = re.compile(
            rf"\bexample\s*:\s*type_of%\s+@{re.escape(qual_s)}\s*:=\s*@{re.escape(qual_p)}\b"
        )
        print_ax_pat = re.compile(rf"#print\s+axioms\s+{re.escape(qual_p)}\b")
        if not type_eq_pat.search(combined_checks):
            missing_pairings.append(f"Missing `type_of%` comparator for `{qual_s}` -> `{qual_p}`")
        if not print_ax_pat.search(combined_checks):
            missing_pairings.append(f"Missing `#print axioms {qual_p}` in Check/")

    if missing_pairings:
        errors.append(f"Comparator pairing gaps: {missing_pairings}")

    # ------------------------------------------------------------------
    # Gate 5: In-Memory Negative Mutation Self-Test
    # ------------------------------------------------------------------
    self_tests = run_negative_self_tests(statement_decls or ["dummy_stmt"])
    if not all(self_tests.values()):
        errors.append(f"Internal negative mutation self-test failed: {self_tests}")

    # ------------------------------------------------------------------
    # Gate 6: Optional Core `lean` Kernel Replay (when toolchain present)
    # ------------------------------------------------------------------
    lean_bin = args.lean_bin or shutil.which("lean")
    if lean_bin:
        lean_gate = run_optional_lean_kernel_check(lean_bin, repo_root, manifest)
        if not lean_gate["passed"]:
            errors.append(str(lean_gate.get("error") or lean_gate.get("disallowed_axioms")))
    else:
        lean_gate = {
            "executed": False,
            "status": "SKIPPED_LEAN_NOT_INSTALLED",
            "detail": "No `lean` binary on PATH; static Two-Ledger isolation and SHA-256 locks verified.",
        }
        if args.require_lean:
            errors.append("`--require-lean` specified, but no `lean` binary found on PATH")

    passed = len(errors) == 0
    receipt = {
        "task_id": "ANTIGRAVITY_PASS4_DANDELION_TWO_LEDGER_LEAN_HARNESS",
        "verifier": "verification/two_ledger/verify_two_ledger.py",
        "manifest_sha256": manifest_sha256,
        "verifier_sha256": sha256_bytes(pathlib.Path(__file__).resolve().read_bytes()),
        "passed": passed,
        "code_shokunin_unlatched": CODE_SHOKUNIN_UNLATCHED if passed else 0,
        "wall_ms": round((time.perf_counter() - t0) * 1000.0, 2),
        "gates": {
            "gate1_sha256_locks": sha256_checks,
            "gate2_static_hygiene": {
                "lean_files_scanned": len(all_lean_files),
                "forbidden_token_hits": len(forbidden_violations),
                "external_import_hits": len(external_import_violations),
                "sorry_outside_statements_hits": len(illegal_sorry_hits),
                "intentional_sorry_in_statements": len(statement_sorry_hits),
            },
            "gate3_two_ledger_isolation": {
                "statement_declarations_checked": statement_decls,
                "proof_files_scanned": [pf.relative_to(repo_root).as_posix() for pf in proof_files],
                "value_level_references_in_proofs": len(proof_isolation_violations),
            },
            "gate4_comparator_coverage": {
                "paired_theorems": len(statement_decls),
                "missing_pairings": missing_pairings,
            },
            "gate5_negative_self_tests": self_tests,
            "gate6_optional_lean_kernel": lean_gate,
        },
        "errors": errors,
    }

    payload = json.dumps(receipt, indent=2)
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(payload + "\n", encoding="utf-8")
    print(payload)
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
