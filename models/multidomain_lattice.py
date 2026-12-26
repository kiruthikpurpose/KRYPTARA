# Multi-domain epoch ordering as a bounded join-semilattice. [C]
# Models classical-to-PQC and multi-CA trust transitions across independent domains where:
#   - Each domain d has a monotonically non-decreasing epoch e_d (u32) and algorithm generation g_d
#     ordered by a strict migration lattice (classical < hybrid < pq_only).
#   - A global vector-clock state V maps domain -> (epoch, alg_gen, root_digest).
#   - Cross-domain receipts declare causal predecessor vectors (deps). A receipt is admissible iff:
#       1. Domain epoch strictly advances (or stays equal with identical root — idempotent replay).
#       2. Equivocation is rejected: same (domain, epoch) with a different root_digest -> REJECT.
#       3. Algorithm downgrade is rejected: new alg_gen < current domain floor alg_gen -> REJECT.
#       4. Every causal dependency (dep_d, dep_epoch) is already satisfied (<= V[dep_d].epoch) —
#          preventing split-view / out-of-order cross-domain jumps.
#       5. Domain-graph dependencies are acyclic (no circular trust bootstrapping).
#   - Join (merge) of two replica states V1, V2 is commutative, associative, and idempotent, and
#     fails closed (raises ValueError) on equivocation at any shared (domain, epoch).
#
# Relation to existing theory: complements models/merkle_inclusion.py (single-log RFC 9162
# consistency) and models/second_domain_ca_root.py (CA root governance) by providing the
# cross-domain ordering and downgrade-rejection rules.
import hashlib
import sys
from dataclasses import dataclass

ALG_CLASSICAL = 1
ALG_HYBRID = 2
ALG_PQ_ONLY = 3
ALG_NAMES = {ALG_CLASSICAL: "classical", ALG_HYBRID: "hybrid", ALG_PQ_ONLY: "pq_only"}


@dataclass(frozen=True)
class DomainState:
    epoch: int
    alg_gen: int
    root: bytes


@dataclass(frozen=True)
class CrossDomainReceipt:
    domain: str
    epoch: int
    alg_gen: int
    root: bytes
    deps: tuple  # tuple of (dep_domain, min_epoch)


def _h(tag: str) -> bytes:
    return hashlib.sha256(tag.encode("utf-8")).digest()


def has_cycle(edges: dict) -> bool:
    """Detect circular trust dependencies between domains."""
    state = {}

    def dfs(node):
        state[node] = 1
        for nxt in edges.get(node, ()):
            if state.get(nxt) == 1:
                return True
            if nxt not in state and dfs(nxt):
                return True
        state[node] = 2
        return False

    return any(n not in state and dfs(n) for n in list(edges))


class LatticeError(ValueError):
    pass


def apply_receipt(view: dict, rcpt: CrossDomainReceipt, allow_equal_gen: bool = True) -> dict:
    """Validate and apply a cross-domain receipt to `view` (pure: returns a new dict).
    Raises LatticeError (fail-closed) on any downgrade, rollback, equivocation, or missing dep."""
    if rcpt.alg_gen not in ALG_NAMES:
        raise LatticeError(f"unknown alg_gen {rcpt.alg_gen}")
    if rcpt.epoch < 0 or rcpt.epoch >= (1 << 32):
        raise LatticeError("epoch out of u32 bounds")
    if len(rcpt.root) != 32:
        raise LatticeError("root digest must be 32 bytes")

    cur = view.get(rcpt.domain)
    if cur is not None:
        if rcpt.epoch < cur.epoch:
            raise LatticeError(f"rollback in {rcpt.domain}: {rcpt.epoch} < {cur.epoch}")
        if rcpt.epoch == cur.epoch:
            if rcpt.root != cur.root or rcpt.alg_gen != cur.alg_gen:
                raise LatticeError(f"equivocation in {rcpt.domain} at epoch {rcpt.epoch}")
            return dict(view)  # idempotent duplicate
        if rcpt.alg_gen < cur.alg_gen:
            raise LatticeError(
                f"algorithm downgrade in {rcpt.domain}: {ALG_NAMES[rcpt.alg_gen]} < {ALG_NAMES[cur.alg_gen]}"
            )
        if not allow_equal_gen and rcpt.alg_gen == cur.alg_gen:
            raise LatticeError(f"non-advancing alg_gen in {rcpt.domain}")

    for dep_domain, min_epoch in rcpt.deps:
        if dep_domain == rcpt.domain:
            raise LatticeError(f"self-dependency in {rcpt.domain}")
        d_cur = view.get(dep_domain)
        if d_cur is None or d_cur.epoch < min_epoch:
            have = None if d_cur is None else d_cur.epoch
            raise LatticeError(f"unsatisfied dep {dep_domain}>={min_epoch} (have {have})")

    out = dict(view)
    out[rcpt.domain] = DomainState(rcpt.epoch, rcpt.alg_gen, rcpt.root)
    return out


def join_views(v1: dict, v2: dict) -> dict:
    """Partial-order join (least upper bound) of two replica views.
    Commutative, associative, idempotent; raises LatticeError on equivocation or downgrade."""
    out = {}
    for dom in sorted(set(v1) | set(v2)):
        a, b = v1.get(dom), v2.get(dom)
        if a is None:
            out[dom] = b
        elif b is None:
            out[dom] = a
        elif a.epoch == b.epoch:
            if a.root != b.root or a.alg_gen != b.alg_gen:
                raise LatticeError(f"join equivocation in {dom} at epoch {a.epoch}")
            out[dom] = a
        else:
            lo, hi = (a, b) if a.epoch < b.epoch else (b, a)
            if hi.alg_gen < lo.alg_gen:
                raise LatticeError(f"join downgrade in {dom} between epochs {lo.epoch} and {hi.epoch}")
            out[dom] = hi
    return out


def _self_test() -> int:
    failures = 0

    def check(name, cond):
        nonlocal failures
        print(f"  {name}: {'OK' if cond else 'FAIL'}")
        if not cond:
            failures += 1

    def rejects(name, fn):
        threw = False
        try:
            fn()
        except LatticeError:
            threw = True
        check(name, threw)

    v = {}
    v = apply_receipt(v, CrossDomainReceipt("root-ca", 1, ALG_CLASSICAL, _h("r1"), ()))
    v = apply_receipt(v, CrossDomainReceipt("tls-ca", 1, ALG_CLASSICAL, _h("t1"), (("root-ca", 1),)))
    v = apply_receipt(v, CrossDomainReceipt("root-ca", 2, ALG_HYBRID, _h("r2"), ()))
    v = apply_receipt(v, CrossDomainReceipt("tls-ca", 2, ALG_HYBRID, _h("t2"), (("root-ca", 2),)))
    v = apply_receipt(v, CrossDomainReceipt("root-ca", 3, ALG_PQ_ONLY, _h("r3"), ()))
    check("monotone classical -> hybrid -> pq_only chain accepted",
          v["root-ca"].alg_gen == ALG_PQ_ONLY and v["tls-ca"].epoch == 2)

    # Idempotent replay
    v_dup = apply_receipt(v, CrossDomainReceipt("root-ca", 3, ALG_PQ_ONLY, _h("r3"), ()))
    check("idempotent replay preserves exact view", v_dup == v)

    # Rejections
    rejects("reject epoch rollback",
            lambda: apply_receipt(v, CrossDomainReceipt("root-ca", 2, ALG_PQ_ONLY, _h("r2b"), ())))
    rejects("reject equivocation at same epoch",
            lambda: apply_receipt(v, CrossDomainReceipt("root-ca", 3, ALG_PQ_ONLY, _h("r3-fork"), ())))
    rejects("reject PQC -> hybrid downgrade",
            lambda: apply_receipt(v, CrossDomainReceipt("root-ca", 4, ALG_HYBRID, _h("r4-down"), ())))
    rejects("reject unsatisfied cross-domain dependency",
            lambda: apply_receipt(v, CrossDomainReceipt("tls-ca", 3, ALG_PQ_ONLY, _h("t3"), (("root-ca", 4),))))
    rejects("reject unknown domain dependency",
            lambda: apply_receipt(v, CrossDomainReceipt("tls-ca", 3, ALG_PQ_ONLY, _h("t3"), (("ghost", 1),))))
    rejects("reject self-dependency",
            lambda: apply_receipt(v, CrossDomainReceipt("tls-ca", 3, ALG_PQ_ONLY, _h("t3"), (("tls-ca", 2),))))

    # Join-semilattice algebraic laws (commutativity, associativity, idempotence)
    a = {"root-ca": DomainState(2, ALG_HYBRID, _h("r2")), "tls-ca": DomainState(1, ALG_CLASSICAL, _h("t1"))}
    b = {"root-ca": DomainState(3, ALG_PQ_ONLY, _h("r3")), "pkg-ca": DomainState(1, ALG_HYBRID, _h("p1"))}
    c = {"tls-ca": DomainState(2, ALG_HYBRID, _h("t2")), "pkg-ca": DomainState(2, ALG_PQ_ONLY, _h("p2"))}
    check("join commutative", join_views(a, b) == join_views(b, a))
    check("join associative", join_views(join_views(a, b), c) == join_views(a, join_views(b, c)))
    check("join idempotent", join_views(a, a) == a)

    fork = {"root-ca": DomainState(2, ALG_HYBRID, _h("r2-equiv"))}
    rejects("join rejects equivocation", lambda: join_views(a, fork))

    down = {"root-ca": DomainState(4, ALG_CLASSICAL, _h("r4-down"))}
    rejects("join rejects downgrade across replicas", lambda: join_views(b, down))

    check("acyclic dependency graph accepted",
          not has_cycle({"tls-ca": ["root-ca"], "pkg-ca": ["root-ca"]}))
    check("cyclic trust bootstrap detected",
          has_cycle({"a": ["b"], "b": ["c"], "c": ["a"]}))

    print(f"multidomain_lattice failures={failures}")
    return failures


if __name__ == "__main__":
    sys.exit(1 if _self_test() else 0)
