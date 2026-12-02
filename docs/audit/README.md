# Audit

> 用途：说明架构审查、设计评审与事后分析报告的存放规范。
> 更新时机：审计/审查文档新增或用途变化时。

本目录用于存放架构审查、设计评审、代码审查报告和事后分析（post-mortem）。

- [`AUDIT-000-audit-template.md`](AUDIT-000-audit-template.md)：当前只读审计模板，保留0～8章、10个领域与问题总表；动态清单、Windows Debug门禁、持久证据、历史ID和已知项复核规则供新审计复制填写。
- [`AUDIT-001-code-quality-audit-2026-08-16.md`](AUDIT-001-code-quality-audit-2026-08-16.md)：2026-08-16 审计及复审历史，原发现/状态/风险接受证据以报告第7～8章为准；实施历史见 [归档](../archive/audit-001-code-quality-fix-phases.md)。
- [`AUDIT-002-code-quality-audit-2026-08-31.md`](AUDIT-002-code-quality-audit-2026-08-31.md)：2026-08-31 审计及复审历史，承接既有项；实施历史见 [归档](../archive/audit-002-code-quality-fix-phases.md)，不把初审计数当当前状态。
- [`AUDIT-003-code-quality-audit-2026-09-15.md`](AUDIT-003-code-quality-audit-2026-09-15.md)：2026-09-15 审计及历史闭环证据；实施历史见 [归档](../archive/audit-003-code-quality-fix-phases.md)，后续新反证由新报告携原ID追踪。
- [`AUDIT-004-code-quality-audit-2026-10-02.md`](AUDIT-004-code-quality-audit-2026-10-02.md)：保留首次审计基线并追加软件实施证据复审；问题身份与当前状态只看第 8 章，完整修复历史及配方见 [归档](../archive/audit-004-code-quality-fix-phases.md)，实机范围仍单独验收。
- [`AUDIT-005-code-quality-audit-2026-12-02.md`](AUDIT-005-code-quality-audit-2026-12-02.md)：2026-12-02 全量只读审计；第 8 章登记 53 项本轮新发现（P1 1、P2 26、P3 26）并与 AUDIT-004 的 54 项复核分区。**Phase A 7 项、Phase B 10 项、Phase C 7 项与 Phase D 12 项已关闭**（报告第 7.2/7.3/7.4/7.5 节与 EVID-012/013/014/015）；Phase E–F 规划见 [当前迭代](../roadmap/current-iteration.md#1-audit-005-修复阶段)，报告第 8 章为唯一问题状态源；本索引不维护进度或关闭状态。

项目状态只在 [roadmap](../roadmap/roadmap.md) 维护，当前小阶段任务见 [current-iteration](../roadmap/current-iteration.md)。AUDIT-004 Phase 已完成的软件记录归档；本次用户明确授权更新 AUDIT-004 的复审和状态，原发现/证据保留，AUDIT-001～003 不回写。本索引不另维护问题计数或关闭状态。
