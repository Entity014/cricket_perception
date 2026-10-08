# Research / Thesis Master Flow

> Generic engineering-research workflow for a thesis or research project.
> The flow is organized into five major phases, with cross-cutting engineering principles such as Risk Management, QA/QC/V&V, Traceability, Reproducibility, Configuration Management, and Change Control.

---

## Where each step lives in this repo

| Step | Location |
|---|---|
| 1–3 Problem, literature, gap | [literature_review.md](literature_review.md), [references.bib](references.bib), [farm_visit_questions.md](farm_visit_questions.md) |
| 4–5 Objective, question / hypothesis | [experiments.md](experiments.md) (per-experiment hypothesis), paper Introduction |
| 6–8 Requirements, candidates, method selection | [superpowers/specs/](superpowers/specs/) |
| 9 Methodology (frozen before running) | [experiments.md](experiments.md) entry: hypothesis + metric / gate, `configs/<name>.yaml` |
| 10 Implementation | `src/cricket_perception/`, `tests/` |
| 11 Execution | `scripts/run_experiment.py` → `runs/<id>/` |
| 12–13 Evaluation, analysis | `scripts/make_figures.py` → `paper/figures/`, `paper/tables/` |
| Traceability (question → claim) | claim → evidence table in [experiments.md](experiments.md) |
| 14–18 Results … future work | [../paper/main.tex](../paper/main.tex) |

---

## Overview

```text
A. DEFINE
Problem
→ Literature
→ Gap
→ Objective
→ Question

B. DESIGN
Requirements
→ Success Criteria
→ Candidate Solutions
→ Select Method

C. EXECUTE
Methodology
→ Implementation
→ Experiment
→ Validation
→ Analysis

D. INTERPRET
Results
→ Discussion
→ Conclusion
→ Limitations

E. ITERATE
Future Work
→ next research cycle
```

Cross-cutting principles:

```text
Risk Management   : Design → Limitations
QA / QC / V&V     : Methodology → Analysis
Traceability      : Question → Experiment → Metric → Evidence → Claim
Reproducibility   : Methodology → Analysis
Configuration Mgmt: Method Selection → Analysis
Change Control    : Method Selection → Analysis
```

---

# PHASE A — DEFINE THE RESEARCH PROBLEM

## 1. Problem Identification

- Observe problem / phenomenon
- Motivation
- Scope
- Why does this problem matter?

## 2. Literature Review

- What is already known?
- Existing methods
- Strengths / weaknesses
- Assumptions
- Contradictory findings
- State of the art

## 3. Research Gap

- What is still unknown?
- What cannot existing methods do?
- What needs to be improved / explained?

## 4. Research Objective

- Main objective
- Specific objectives

## 5. Research Question / Hypothesis

- What exactly are we trying to answer?
- What relationship / mechanism are we testing?
- What result do we expect?

---

# PHASE B — DEFINE SUCCESS & DESIGN THE SOLUTION

## 6. Requirements / Success Criteria

- What must the solution be able to do?
- What constraints must it satisfy?
- What metrics indicate success?
- What is PASS / FAIL?

### Risk — Requirement Risk

- Which requirements are critical?
- Which requirements are ambiguous?
- Which requirements cannot yet be measured?
- What is the impact if a requirement fails?

---

## 7. Candidate Solution / Concept Development

- What possible approaches could solve the gap?
- What engineering / scientific principles can be used?
- What does literature suggest?
- What are the expected risks / limitations?

### Risk — Concept Risk

- What assumptions does each candidate make?
- Technical feasibility?
- Computational / resource cost?
- Integration risk?
- Expected failure modes?

---

## 8. Method Selection / Proposed Method

- Compare candidate methods
- Select the minimum justified solution
- Define system / model / architecture
- Define assumptions and boundaries

### Risk — Method / Architecture Risk

- Capability risk
- Complexity risk
- Training-time / compute risk
- Implementation risk
- Prefer the minimum complexity that still satisfies requirements

---

# PHASE C — PLAN, BUILD, RUN & VALIDATE

## 9. Research Methodology

- Experimental design
- Control / Treatment
- Baselines
- Ablations
- Independent / dependent / controlled variables
- Data collection plan
- Evaluation protocol

### QA — Research Design Quality

- Freeze hypotheses before experiments
- Freeze PASS / FAIL criteria before seeing results
- Identify independent / dependent / controlled variables
- Identify possible confounders
- Ensure fair Control vs Treatment comparison
- Define replication / sample / seed plan
- Define inclusion / exclusion criteria
- Define failure-handling rules

### Traceability

```text
Research Question
      ↓
Experiment
      ↓
Metric
      ↓
Acceptance Criterion
```

### Risk — Experimental Design Risk

- Confounding risk
- Insufficient samples / seeds
- Unfair baseline
- Measurement risk
- Define mitigation **before** the experiment

---

## 10. Implementation

- Build the proposed method
- Environment / hardware / software setup
- Verify that the implementation matches the intended design

### QA / Verification — Implementation Quality

- Requirement-to-implementation traceability
- Unit tests
- Integration tests
- Interface / I/O checks
- Configuration validation
- Parameter / hyperparameter logging
- Software version control
- Environment / dependency freezing
- Random-seed control
- Reproducibility check

**Verification question:**

> Did we build the method correctly according to the intended design?

### Risk — Technical Risk

- Software bugs
- Interface mismatch
- Numerical instability
- Dependency / version failure
- Rollback / fallback plan

---

## 11. Experiment Execution

- Run experiments
- Collect data
- Replicate / repeat
- Record artifacts

### QA / QC — Experimental Process Control

- Follow the frozen experimental protocol
- Keep the same conditions for Control / Treatment
- Seed / sample bookkeeping
- Automatic logging completeness
- Checkpoint / artifact integrity
- Detect crashed / corrupted runs
- Record deviations from protocol
- Prevent post-hoc tuning after seeing results
- Repeatability checks

**QC question:**

> Was the experiment executed correctly, and is the collected data trustworthy?

### Risk — Operational Risk

- Crashed runs
- Corrupted artifacts
- Compute / resource failure
- Protocol deviation
- Update the Risk Register

---

## 12. Evaluation & Validation

- Evaluate metrics
- Compare Control / Treatment / Baseline
- Ablation
- Robustness
- Generalization
- Requirement satisfaction

### QA / V&V — Evidence Quality

- Verify metric implementation
- Validate that each metric represents the intended requirement
- Check acceptance criteria
- Baseline comparison
- Ablation validation
- Regression testing
- Robustness testing
- Generalization testing
- Cross-seed / cross-condition validation
- Check requirement coverage

**Validation question:**

> Did we build the right method, and does it solve the intended problem?

### Risk — Residual Risk

- What risks still remain?
- Robustness risk
- Generalization risk
- Safety / deployment risk
- Is the residual risk acceptable?

---

## 13. Data Analysis

- Statistical analysis
- Error / uncertainty analysis
- Causal interpretation
- Alternative explanations

### QA — Analysis Integrity

- Use appropriate statistical methods
- Report uncertainty / confidence intervals
- Check assumptions of statistical methods
- Define outlier handling rules
- Avoid cherry-picking
- Account for multiple comparisons when needed
- Distinguish correlation from causation
- Consider alternative explanations
- Separate observation from interpretation
- Report negative results

### Reproducible Analysis Chain

```text
Raw Data
   ↓
Processing
   ↓
Statistics
   ↓
Figures / Tables
   ↓
Reported Claim
```

### Risk — Inference / Claim Risk

- False positive / false negative
- Multiple-comparison risk
- Weak causal inference
- Overgeneralization
- Unsupported claim risk

---

# PHASE D — REPORT & INTERPRET THE EVIDENCE

## 14. Results

- What did the experiments actually show?

## 15. Discussion

- Why did it work / fail?
- Does the evidence support the hypothesis?
- How does it relate to previous work?
- Engineering trade-offs
- Which predicted risks actually occurred?
- Were the risk mitigations effective?
- What can / cannot be claimed?

## 16. Conclusion

- Answer the Research Questions
- Answer the Research Objective
- State the Contributions

## 17. Limitations

- Scientific limitations
- Engineering limitations
- Residual risks
- Boundary of claims / generalization

---

# PHASE E — NEXT RESEARCH CYCLE

## 18. Future Work

- What remains unresolved?
- Which residual risks should be investigated?
- Which limitations are worth addressing?
- What becomes the next research question?

---

# Cross-Cutting Engineering Governance

```text
Requirements Traceability
        └─────────────── 5 → 13

Risk Management
        └─────────────── 6 → 17

QA / QC / V&V
        └─────────────── 9 → 13

Reproducibility
        └─────────────── 9 → 13

Configuration Management
        └─────────────── 8 → 13

Change Control
        └─────────────── 8 → 13
```

## What each principle means

### Scientific Method
How do we formulate a question, test it, and draw evidence-based conclusions?

### Requirements Engineering
What must the proposed solution be able to do, and how do we know when it succeeds?

### Systems Engineering
How do we decompose the system, define interfaces, and manage integration?

### Risk Management
What could fail, what would the impact be, and how will we mitigate or monitor it?

### QA / QC
How do we design a reliable process and detect defects in outputs or experimental artifacts?

### Verification
Did we build the method correctly according to the intended design?

### Validation
Did we build the right method for the research problem?

### Traceability
Can every requirement, experiment, metric, and claim be traced to evidence?

### Reproducibility
Can the implementation, experiment, and analysis be repeated from recorded code, configuration, environment, seeds, and artifacts?

### Configuration Management
Can we identify exactly which code, data, model, environment, and configuration produced each result?

### Change Control
Is every change justified by a requirement, defect, risk, or evidence rather than by ad-hoc experimentation?

---

# Compact Master Tree

```text
RESEARCH / THESIS MASTER FLOW
│
├─ PHASE A — DEFINE
│  ├─ 1. Problem Identification
│  ├─ 2. Literature Review
│  ├─ 3. Research Gap
│  ├─ 4. Research Objective
│  └─ 5. Research Question / Hypothesis
│
├─ PHASE B — DESIGN
│  ├─ 6. Requirements / Success Criteria
│  │    └─ Risk: Requirement Risk
│  ├─ 7. Candidate Solution / Concept Development
│  │    └─ Risk: Concept Risk
│  └─ 8. Method Selection / Proposed Method
│       └─ Risk: Method / Architecture Risk
│
├─ PHASE C — EXECUTE
│  ├─ 9. Research Methodology
│  │    ├─ QA: Research Design Quality
│  │    └─ Risk: Experimental Design Risk
│  ├─ 10. Implementation
│  │    ├─ QA / Verification
│  │    └─ Risk: Technical Risk
│  ├─ 11. Experiment Execution
│  │    ├─ QA / QC
│  │    └─ Risk: Operational Risk
│  ├─ 12. Evaluation & Validation
│  │    ├─ QA / V&V
│  │    └─ Risk: Residual Risk
│  └─ 13. Data Analysis
│       ├─ QA: Analysis Integrity
│       └─ Risk: Inference / Claim Risk
│
├─ PHASE D — INTERPRET
│  ├─ 14. Results
│  ├─ 15. Discussion
│  ├─ 16. Conclusion
│  └─ 17. Limitations
│
└─ PHASE E — ITERATE
   └─ 18. Future Work
```
