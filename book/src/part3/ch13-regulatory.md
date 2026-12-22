# The regulatory landscape for a PET scanner {#ch13}

::: box-why
Your scanner is a medical device in the EU and the US. A regulation decides its class, the class
decides who checks the design, and the design must show, in records others can read, that it is safe
and performs. When your faster merger changes which singles count as a late single, the quality
engineer asks which requirement IDs it touches, whether the risk analysis holds, and whether the
notified body must hear of it. Your tests and change requests answer. This chapter maps the field
and starts MiniDAQ's file.
:::

**Before you start.** Chapter 6 (architecture and decision records), Chapter 7 (the SOUP list and
the SBOM) and Chapter 12 (the run record and the patient-data boundary). No physics or C++ is needed
beyond that, and the exercises are in Python. Reading: about 3 hours. Exercises: 5 hours. Milestone:
2 hours.

## Why regulation shapes software

### The intuition

A regulator asks one question in many forms: *how do you know?* Does the scanner measure what it
claims? Did a change break it? "I tested it" is not enough: the answer must be in records someone
else can read years later.

So regulation is about process and evidence, hardly ever about code. It does not say "use a bounded
queue"; it says the device must be safe, the software must follow a life cycle that manages risk,
and you must be able to show it. Your design decisions stay yours, made deliberately, written down,
verified and kept under control.

### Regulations, standards and guidance

Three kinds of document make up the frame, binding in different ways:

- **Regulations are law.** The EU MDR, the US Federal Food, Drug, and Cosmetic Act with its rules in
  Title 21 of the Code of Federal Regulations, and the Swiss Medical Devices Ordinance say what must
  be achieved and who is responsible.
- **Standards are agreed ways to meet the law.** ISO 13485, ISO 14971, IEC 62304 and the others are
  voluntary in principle. In the EU, a standard the Commission has *harmonised* gives a *presumption
  of conformity*; in the US, FDA *recognizes* consensus standards, and a submission can declare
  conformity to them. Either way the main standards are expected, as the state of the art.
- **Guidance explains how the regulator reads the law.** FDA guidance and the EU's Medical Device
  Coordination Group (MDCG) documents are not binding, but departing from them needs a convincing
  reason.

A fourth kind lives inside the company: the quality management system's procedures (Chapter 16).
Figure [](#fig-ch13-frame) puts the four together.

```{.figure #fig-ch13-frame src="book/figures/tikz/ch13/frame.tex" caption="The regulatory frame. Standards and guidance explain how to meet the law; the company's procedures say how it is done here; engineering records are the evidence." alt="Four stacked levels: regulations at the top, standards below them, QMS procedures, and engineering records at the bottom, each pointing up to the level it serves. Guidance sits beside the standards and points to the regulations." width="80%"}
```

### What the manufacturer owns

The obligations fall on the *manufacturer*, the legal entity that sells the device under its name:
the intended purpose, the technical documentation, the quality management system, monitoring and
incident reports.

## The EU Medical Device Regulation

### The shape of the regulation

Regulation (EU) 2017/745, the MDR, replaced the Medical Device Directive and has applied in every
member state since 26 May 2021. Its articles say who must do what; its seventeen annexes give the
details. Five annexes matter most to a software lead:

| Annex | Content | Where you meet it |
|---|---|---|
| I | General safety and performance requirements (GSPR) | Every design input traces to them |
| II and III | Technical documentation, and post-market surveillance documentation | What your documents become part of |
| VIII | Classification rules | Why the scanner is class IIa |
| IX | Conformity assessment based on a quality management system and assessment of technical documentation | What the notified body audits |
| XIV | Clinical evaluation and post-market clinical follow-up | Where performance claims are justified |

### Annex I: the requirements a device must meet

Annex I lists the general safety and performance requirements. Its Chapter I asks that the device
perform as intended and be safe, that risks be reduced as far as possible without harming the
benefit-risk ratio, and that risk management continue over the device's life. Section 17 of
Chapter II, written for software, asks in short that:

- electronic programmable systems, including software, ensure repeatability, reliability and
  performance in line with their intended use, and handle a single fault condition by appropriate
  means;
- software is developed according to the state of the art, taking into account the development life
  cycle, risk management including information security, verification and validation;
- the minimum requirements on hardware, IT networks and IT security measures are set out, including
  protection against unauthorized access.

Read as a DAQ engineer: "repeatability, reliability and performance" is Chapters 10 and 11; "a
single fault condition" is Chapter 12's faulted run when an fsync fails; "state of the art ... life
cycle ... risk management" is IEC 62304 and ISO 14971, which matter even where not harmonised; "IT
networks" is Chapter 9's dedicated readout network, which the intended use must state.

Chapter III of Annex I, on labels and instructions for use, asks that software be identifiable by
its version (verify the exact requirement for your device); the requirements on measuring functions
apply to any number the scanner reports.

### Classification

The class (I, IIa, IIb or III, by the 22 rules of Annex VIII) decides how much independent checking
a device gets. Two implementing rules fix the DAQ software's class before any software rule is read:

- *Implementing rule 3.3*: "Software, which drives a device or influences the use of a device,
  shall fall within the same class as the device. If the software is independent of any other
  device, it shall be classified in its own right."
- *Implementing rule 3.5*: if several rules, or several sub-rules of one rule, apply to the same
  device, the strictest rule and sub-rule resulting in the higher class apply.

The scanner is an active diagnostic device under Rule 10: "Active devices intended for diagnosis and
monitoring are classified as class IIa: ... if they are intended to image in vivo distribution of
radiopharmaceuticals". Its last paragraph puts "active devices intended to emit ionizing radiation
and intended for diagnostic or therapeutic radiology", and devices that control them, in class IIb;
a PET scanner emits no radiation of its own.

### A worked example: three scanners and their software

1. **A dedicated brain PET scanner.** Rule 10, "image in vivo distribution of radiopharmaceuticals":
   class IIa.
2. **Its DAQ software.** It drives the scanner, so implementing rule 3.3 gives it the scanner's
   class: IIa. Rule 11, the software rule, is for software classified in its own right.
3. **A PET/CT scanner.** Rule 10 applies twice: PET (IIa) and CT, which emits ionizing radiation for
   diagnosis (IIb). Implementing rule 3.5 takes the stricter: IIb, and by rule 3.3 its DAQ software
   is IIb too.

The class belongs to the device, not the code, and it is not the IEC 62304 software safety class (A,
B or C) of Chapter 14. Exercise 13.3 encodes these rules in a small model.
Figure [](#fig-ch13-classes) draws the three cases.

```{.figure #fig-ch13-classes src="book/figures/tikz/ch13/classes.tex" caption="The worked classification example. The class follows the device: the same DAQ software is class IIa in a PET scanner and IIb in a PET/CT." alt="Two rows. A brain PET scanner goes through Rule 10 to class IIa, and its DAQ software inherits IIa by implementing rule 3.3. A PET/CT scanner gets IIa for the PET part and IIb for the CT part, rule 3.5 takes the stricter IIb, and its DAQ software inherits IIb." width="100%"}
```

Standalone reconstruction or quantification software, sold for several manufacturers' scanners,
falls under Rule 11: IIa if it provides information for diagnostic decisions, IIb if such a decision
can cause a serious deterioration of health, III if it can cause death or an irreversible
deterioration. MDCG 2019-11 explains how Rule 11 applies; cite its current revision.

### Conformity assessment and the CE marking

Before a device carries the CE marking, its conformity must be assessed. For class I the
manufacturer declares it alone (with exceptions); from class IIa upward a *notified body* takes
part, an independent organization listed in the EU's NANDO database.

For class IIa the usual route is Annex IX: the notified body audits the quality management system
(in practice against ISO 13485) and assesses the technical documentation of representative devices
(Article 52(6); verify the route your notified body applies). It issues certificates, carries out
surveillance audits, including unannounced ones, and approves in advance any planned substantial
change to the quality management system or the range of devices it covers (Annex IX, section 2.4);
section 4.10 adds change approval for class III and the class IIb implantables of Article 52(4). The
manufacturer then signs the EU declaration of conformity. The notified body's change procedure
decides whether your release ships on time, which makes change impact analysis (Exercise 13.2) an
engineering skill.

### Economic operators, people and registration

- **Authorized representative.** A manufacturer outside the EU, Swiss ones included since May 2021,
  appoints one inside it (Article 11).
- **Person responsible for regulatory compliance.** At least one per manufacturer (Article 15), who
  makes sure, among other things, that the technical documentation is current and vigilance
  obligations are met.
- **Unique device identification (UDI)** on the label and in the database; for software, the UDI
  rules decide which changes need a new identifier (Annex VI, Part C, section 6.5).
- **EUDAMED**, the European database on medical devices: its first four modules (actor registration,
  UDI and device registration, notified bodies and certificates, market surveillance) became
  mandatory in 2026 (see the table).

### The 2025 reform proposal

The MDR's application was postponed by a year in 2020, and Regulation (EU) 2023/607 extended the
transition for devices certified under the old directives. On 16 December 2025 the Commission
proposed a targeted revision: continuous surveillance instead of the five-year certificate limit,
adjusted classification rules including Rule 11, changed notified body procedures, and a longer
serious-incident reporting deadline. Until it applies, plan to the regulation in force.

| Dated fact (EU) | Status at the time of writing (start of December 2026) |
|---|---|
| EUDAMED, first four modules | Mandatory on 28 May 2026, six months after Commission Decision (EU) 2025/2371 of 26 November 2025 was published, under the gradual roll-out of Regulation (EU) 2024/1860. Devices already on the market registered by 28 November 2026; notified bodies enter earlier certificates by 28 May 2027. Check the Commission's EUDAMED pages. |
| MDR reform, file 2025/0404(COD) | Parliament's public health committee adopted its report on 3 December (trade press); plenary vote pending; the Council settling its general approach (a Council document of 27 November 2026 carries member states' statements); negotiations not started, so adoption before 2027 is unlikely. Check the legislative file. |

::: box-mistakes
- **Confusing the MDR class with the IEC 62304 safety class.** The first is the device's, from Annex
  VIII; the second is each software item's, from the risk analysis. A class IIa scanner can contain
  class C software items.
- **Assuming the notified body only looks at documents.** Auditors sample records: a test report,
  a code review, a problem report.
:::

## The United States

### Classification and pathways

The US classifies devices by type: each has a classification regulation in 21 CFR parts 862 to 892,
whose class (I, II or III) decides the pathway:

- **Premarket notification, 510(k).** For most class II devices: the device is *substantially
  equivalent* to a legally marketed *predicate*, with the same intended use and no new questions of
  safety and effectiveness. FDA clears it; it does not "approve" it.
- **De Novo.** For a novel device of low to moderate risk with no predicate; if granted, the type
  gets a new classification regulation.
- **Premarket approval, PMA.** For class III devices, usually with clinical data. FDA approves it.

PET scanners are "emission computed tomography systems" under 21 CFR 892.1200, class II, product
code KPS, cleared by 510(k); PET/CT systems add a product code for the CT. Your device's entry in
FDA's public 510(k) database names its predicate and indications for use.
Figure [](#fig-ch13-routes) puts the two routes side by side.

```{.figure #fig-ch13-routes src="book/figures/tikz/ch13/routes.tex" caption="Routes to market for a PET scanner: the EU's Annex IX conformity assessment and the US 510(k)." alt="Two horizontal flows. EU: quality management system, technical documentation, notified body audit, declaration of conformity, CE marking with the notified body number, with a loop back for surveillance audits. US: QMSR, a predicate device, the 510(k), FDA review and clearance; a note names De Novo and PMA." width="95%"}
```

### What a submission says about software

FDA's guidance "Content of Premarket Submissions for Device Software Functions" (June 2023) replaced
the 2005 "level of concern" with two *documentation levels*:

- **Enhanced**, when a failure or flaw of any device software function could present a
  hazardous situation with a probable risk of death or serious injury, before risk controls are
  applied;
- **Basic**, otherwise.

The level decides how much detail goes into the submission, not how carefully the software is
developed. The software section holds a documentation level evaluation and a software description;
the risk management file; the software requirements specification; the architecture, and the
software design specification (Enhanced); the development, configuration management and maintenance
practices; test documentation, a version history, and the unresolved anomalies. Read that list as
your backlog: a good DAQ team produces every item as a by-product (Chapters 14, 15, 6 and 20).

### The quality system: QMSR

Since 2 February 2026 the US quality system regulation, 21 CFR 820, is the Quality Management System
Regulation (QMSR), which incorporates ISO 13485:2016 by reference. FDA inspects; it does not
certify.

### After clearance: changes

A changed device may need a new 510(k). FDA's guidance "Deciding When to Submit a 510(k) for a
Software Change to an Existing Device" (2017) asks whether the change only strengthens cybersecurity
or restores the cleared specification; whether it introduces or changes a cause of harm or a risk
control for significant harm; and whether it could significantly affect clinical functionality or
performance. A documented "no new 510(k)" decision is normal; an undocumented one is an inspection
finding. For machine-learning functions, FDA also accepts a predetermined change control plan.

### Cybersecurity and reports

Since 2023, section 524B of the FD&C Act covers *cyber devices*, devices with software that can
connect to the internet: their submissions include a vulnerability monitoring plan, a software bill
of materials and evidence of secure design (FDA's premarket cybersecurity guidance, final 2023,
updated June 2025, revised February 2026; Chapter 17).

After the market, 21 CFR 803 requires *medical device reports*:

- within 30 calendar days of becoming aware that a device may have caused or contributed to a
  death or serious injury, or malfunctioned in a way likely to cause one if it recurred;
- within 5 work days when remedial action is needed to prevent an unreasonable risk of
  substantial harm, or when FDA asks.

A foreign manufacturer also registers, lists its devices and names a US agent (21 CFR 807).

::: box-mistakes
- **Saying "FDA approved" for a 510(k).** It is cleared; approval is the PMA's word.
- **Choosing the documentation level to reduce the paperwork.** The level follows from the risk
  before controls.
- **Treating the SBOM as a document for Chapter 17 only.** For a cyber device it is part of the
  submission, and must match the shipped software.
:::

## The standards map

### The documents and their roles

Nine standards and one technical report do most of the work for a PET scanner's software:

| Document | What it covers | In this book |
|---|---|---|
| ISO 13485:2016 | The quality management system: management responsibility, resources, design and development, purchasing, production, measurement, CAPA | Chapter 16 |
| ISO 14971:2019 | Risk management for medical devices: hazards, risk estimation and evaluation, risk controls, residual risk, production and post-production information | Chapter 15 |
| ISO/TR 24971:2020 | Guidance on applying ISO 14971 | Chapter 15 |
| IEC 62304:2006+A1:2015 | The life cycle of medical device software: development, maintenance, risk management, configuration management, problem resolution | Chapter 14 |
| IEC 62366-1:2015+A1:2020 | Usability engineering: use-related hazards and their evaluation | Chapter 15 |
| IEC 60601-1:2005+A1:2012+A2:2020 | Basic safety and essential performance of medical electrical equipment, including programmable systems | Chapters 13, 19 and 25 |
| IEC 60601-1-2:2014+A1:2020 | Electromagnetic disturbances: the immunity and emission tests of medical electrical equipment | Chapter 13 |
| IEC 82304-1:2016 | Product safety and security of health software that runs on general computing platforms | Chapter 13 |
| IEC 81001-5-1:2021 | Security activities in the health software life cycle | Chapter 17 |
| IEC 62443-4-1:2018 | Secure product development for industrial automation, the model for IEC 81001-5-1 | Chapter 17 |

ISO 13485 is a *quality management system* standard, saying nothing specific about software; IEC
62304 is a *life-cycle* standard: what to plan, which activities each safety class needs, what to
record. IEC 62304 assumes a quality management system around it; ISO 13485 does not require IEC
62304, but an auditor checking software development will look for something equivalent.

### How they depend on each other

```{.dot include="book/src/diagrams/ch13-standards.dot" caption="The standards map. An arrow reads \"depends on\": requires is a normative reference, references an informative one, presumption the effect of harmonisation, guidance a technical report explaining a standard. Editions as of 2026." width="100%"}
```

The arrows show what you cannot do alone:

- IEC 62304 requires a risk management process that complies with ISO 14971: the risk file of
  Chapter 15.
- IEC 60601-1 applies ISO 14971 to the whole electrical system and, for programmable systems,
  makes IEC 62304's life cycle apply.
- IEC 62366-1 finds use-related hazards for ISO 14971; IEC 81001-5-1 adds security activities,
  borrowed from IEC 62443-4-1, to IEC 62304's life cycle.

ISO 14971 sits in the middle, depending on nothing but the organization. Verify each arrow against
clause 2, "Normative references", of your editions.

### The device around the software, and the clinical evaluation

The software evidence ends up in documents about the whole scanner:

- **IEC 60601-1, clause 14.** A PET scanner's computers and software make it a *programmable
  electrical medical system* (PEMS). Clause 14 asks for a PEMS life cycle, risk management,
  requirements, an architecture, and system-level verification and validation. Since the 2012
  amendment it makes clauses 4.3, 5, 7, 8 and 9 of IEC 62304 normative, so your IEC 62304 file is
  evidence for the scanner's IEC 60601-1 report.
- **IEC 60601-1-2.** The electromagnetic disturbances standard (2014, amended 2020) sets the
  immunity and emission tests the scanner passes while keeping its essential performance. If that
  performance is stated in counts, such as no coincidence lost without notice, the laboratory sees
  it through the DAQ's counters (assumption: confirm with team which essential performance your
  scanner declares).
- **IEC 82304-1.** Standalone health software on a general computing platform, such as
  reconstruction software, gets product-level requirements from IEC 82304-1:2016 and its life cycle
  from IEC 62304. MiniDAQ, part of a scanner, falls under IEC 60601-1.

All of it feeds the *clinical evaluation* every device has under the MDR (Article 61 and Annex XIV,
Part A): a continuous appraisal of clinical data showing the device is safe, performs and delivers
its claimed benefit. MDCG 2020-1 (March 2020) divides the evidence for software into three parts:

- a valid clinical association between the output and the clinical condition;
- the technical performance: the output is reliable and accurate;
- the clinical performance: the output supports the intended purpose.

For software that drives a device, the clinical evidence is the device's; MiniDAQ's tests and
count-rate performance feed the scanner's technical performance. Intended use, labeling and safety
classification must agree (Chapter 14), and a number quoted from your test report in the clinical
evaluation report must trace to its version and conditions.

### Harmonised, recognized and in force

The MDR's harmonised list changes with each decision amending Implementing Decision (EU) 2021/1182,
and FDA's database lists the recognized editions. Until a new IEC 62304 is out, auditors expect the
2006+A1:2015 edition. The table gives the state at the time of writing;
Figure [](#fig-ch13-timeline) collects the chapter's dates.

| Standard or list | State at the time of writing (2026) |
|---|---|
| MDR harmonised list | Four amending decisions in 2026, the last of 9 November 2026. Listed: EN ISO 13485:2016 and EN ISO 14971:2019, each with its 2021 amendment; Implementing Decision (EU) 2026/1231 of 11 June 2026 added EN 60601-1:2006 with amendment A13:2024. EN 62304, EN 62366-1 and EN IEC 81001-5-1 still not harmonised. Check the Commission's summary list. |
| IEC 62304 second edition | Would cover health software in general and replace the three safety classes with two levels of process rigor. Still a committee draft in 2026; reports of the IEC project plan forecast publication for late 2028, then a transition period. Check the IEC project page (details in Chapter 14). |
| IEC 81001-5-1 | Interpretation sheet published in December 2025; a [second edition]{.idx key="IEC 81001-5-1!second edition"} is being drafted. |

```{.figure #fig-ch13-timeline src="book/figures/tikz/ch13/timeline.tex" caption="Dates a software lead works with, as of December 2026. Hollow markers are forecasts, not yet in force; check each before you rely on it." alt="A timeline from 2006 to 2029 with labelled markers: IEC 62304 in 2006 and its amendment in 2015, ISO 13485 in 2016, the MDR adopted in 2017 and applying in 2021, ISO 14971 in 2019, IEC 81001-5-1 at the end of 2021, FDA software guidance and section 524B in 2023, the MDR reform proposal at the end of 2025, the QMSR with the revised FDA cybersecurity guidance and EUDAMED and swissdamed mandatory, all in 2026, and, hollow, the new EU-Swiss MRA, signed in 2026, applying and the second edition of IEC 62304 forecast later." width="100%"}
```

## Switzerland

Switzerland is not in the EU. Its Medical Devices Ordinance (MedDO, SR 812.213) follows the MDR
closely, with Swissmedic as competent authority. The mutual recognition agreement (MRA) was not
updated when the MDR began to apply in May 2021, so the two sides treat each other as third
countries:

- **Into Switzerland.** CE marking and EU certificates are accepted unilaterally; EU devices need a
  Swiss authorized representative (CH-REP) on the label.
- **Into the EU.** A Swiss manufacturer needs an EU authorized representative, an EU notified body
  and EUDAMED registration.

Three developments are worth following; each may have moved since.

| Development | Status at the time of writing |
|---|---|
| swissdamed registration | Mandatory for new devices from 1 July 2026; for devices already on the market by 31 December 2026. |
| Updated MRA | Signed on 2 March 2026 in the wider EU-Swiss package. Being ratified: in the EU by the Parliament and the Council, in Switzerland by Parliament and probably a referendum. No date of application; late 2027 is the earliest observers expect. |
| Motion 20.3211 (FDA-cleared devices) | On 30 April 2025 the Federal Council decided that private bodies would check them in a simplified conformity assessment that takes account of the FDA's review. Ordinance changes still in preparation; until they apply, an FDA clearance gives no access to the Swiss market. |

## After the market

### Post-market surveillance

Under the MDR the manufacturer watches a device for its whole life, with a post-market surveillance
system and plan proportionate to the risk class (Articles 83 and 84): complaints, service reports,
literature, registries and field data. For class IIa and above, a periodic safety update report
(PSUR, Article 86) is reviewed by the notified body, at least every two years for class IIa and
every year for IIb and III; class I updates a report when necessary (Article 85). Findings flow back
into the risk file, the clinical evaluation and the design.

### Vigilance

An *incident* is a malfunction or deterioration of a device, an inadequacy of its information, or an
undesirable side effect. A *serious incident* "directly or indirectly led, might have led or might
lead to" a death, a serious deterioration of someone's health, or a serious public health threat
(Article 2): no harm needs to have happened. The manufacturer reports it to the competent authority
where it occurred, immediately after establishing a causal relationship, or that one is reasonably
possible, and at the latest (Article 87):

| Situation | Deadline from awareness |
|---|---|
| Serious public health threat | 2 days |
| Death or unanticipated serious deterioration of health | 10 days |
| Any other serious incident | 15 days |

An incomplete first report may be completed later. Non-serious incidents are reported only as a
significant increase in frequency or severity (*trend reporting*, Article 88). A software update,
recall or advice to users that reduces a risk is a *field safety corrective action*, announced in a
field safety notice.

### A worked example: the missing quarter

On Thursday 7 January 2027 a hospital in Germany reports a noisy reconstruction: a quarter of the
coincidences expected for the activity were missing from the list-mode file, and the scan had
already been read as normal.

1. **Is it a serious incident?** A normal read of a scan missing a quarter of its data might have
   led to a missed diagnosis: a potential serious incident, though nobody knows yet whether harm
   occurred. Your procedure decides, not your opinion of the bug.
2. **Which clock?** No death and no known serious deterioration: 15 days from awareness, so the
   German report is due by 22 January 2027.
3. **The US.** A malfunction likely to contribute to a serious injury if it recurred is a 30-day
   report, due 6 February; if a field action is needed to stop the use of affected scanners, the
   five-day report applies, due Thursday 14 January.
4. **The engineering question.** Chapter 12's run record holds the counters of the link, the sorter
   and the writer. If a stage counted the loss, why did nobody see it? If none did, a risk control
   failed silently, the most serious finding. Either way, the investigation relies on what the DAQ
   recorded.

Exercise 13.4 turns the clocks into code. Figure [](#fig-ch13-clocks) shows the three together.

```{.figure #fig-ch13-clocks src="book/figures/tikz/ch13/clocks.tex" caption="The missing quarter as reporting clocks. All of them start at awareness, not when the investigation ends." alt="Timeline from 7 January to 6 February 2027 with three bars from the day of awareness: the EU 15-day serious-incident report due 22 January, the US five-work-day report due 14 January if remedial action is needed, and the US 30-day report due 6 February." width="100%"}
```

### CAPA and the way back to the code

Problems found after release, and serious ones before, go into the *corrective and preventive
action* (CAPA) process: find the root cause, correct it, check the correction, and look for the same
cause elsewhere (Chapter 16). A resulting software change goes through IEC 62304's maintenance
process and change control. Figure [](#fig-ch13-loop) draws the loop.

```{.figure #fig-ch13-loop src="book/figures/tikz/ch13/loop.tex" caption="The post-market loop. Field data returns to the design through vigilance, CAPA and a maintenance release." alt="A cycle of five boxes: device in the field, post-market surveillance, vigilance, CAPA, and maintenance release back to the field, around a central box for the risk file, clinical evaluation and design." width="70%"}
```

### What the DAQ gives post-market surveillance

The DAQ records cheaply, at the time, what an investigation needs later: in MiniDAQ, the
configuration in every list-mode file, the run record with every stage's counters, the audit trail
of control commands, and the `simulated` flag.

::: box-mistakes
- **"No patient was harmed, so it is not serious."** The definition includes incidents that
  might have led to harm.
- **Fixing it quietly.** A software change correcting a field problem is a CAPA outcome and may be a
  field safety corrective action; it needs the records, not only the commit.
- **Logs nobody can read later.** A counter without a timestamp, a run without its configuration or
  a log rotated after a day cannot answer an investigator.
:::

## MiniDAQ's regulatory file

MiniDAQ is a learning project, not a medical device. From this chapter on it carries a regulatory
file in `docs/regulatory/`, written *as if* it were a brain PET scanner's DAQ software, starting
with three documents.

**The intended-use statement** (`intended-use.md`) says what MiniDAQ is for, who uses it, for which
patients and where, and what it is not; everything else traces back to it. Its key sentence: MiniDAQ
produces no image and no diagnostic information, so a lost coincidence is a hazard through the image
it degrades (Chapter 15).

**The regulatory context** (`regulatory-context.md`) places the scanner in the three markets: its
class and why, the pathways, the standards and editions, where each document lives, and the open
questions, with every fact about a regulation marked *verify*.

**The standards map** (`standards-map.dot` and its SVG): the figure above, and Exercise 13.1's
solution.

The test `docs.regulatory` (`tools/check_regulatory.py`) checks that the intended-use statement has
every section a reviewer looks for and says MiniDAQ is not a medical device, that every relative
link resolves, and that the map's SVG and the exercise's solution agree with its source.

::: box-regulated
What the regulatory landscape means for a DAQ engineer's daily work:

- **Every design input traces to something**: the intended use, a general safety and performance
  requirement of Annex I, or a risk control. A requirement that traces to nothing is a preference.
- **Write for the auditor who arrives in three years.** Records must stand alone, name versions and
  say why.
- **Every change has an impact analysis**: requirements, risks, verification, and whether the
  notified body or the FDA must hear about it. You prepare it; regulatory affairs and the change
  control board decide.
- **Field problems come back to you.** Design the counters and records for the complaint
  investigation.
- **The standards have editions.** Know which ones the technical documentation claims.
:::

::: box-askteam
1. Which notified body certifies your scanner, by which route, how does its change notification work
   for software releases, and who is the EU authorized representative?
2. Which FDA documentation level and which 510(k) predicate device did your scanner's submission
   use?
3. What are the IEC 62304 safety classes of the DAQ's software items, and where is the argument
   written down?
4. Which editions of IEC 62304, ISO 14971 and IEC 81001-5-1 does the technical documentation claim,
   and who decides to move?
5. How do field complaints reach the software team, and has a DAQ problem ever been a vigilance
   case?
:::

## Exercises {.unnumbered}

**Exercise 13.1 (E): The standards map.** *Goal:* draw, as one Graphviz diagram, how the regulations
and standards that apply to a PET scanner's software depend on each other, with labeled arrows for
"requires", "references", "presumption" and "guidance". *Time:* 45 minutes. Files: `exercises/ch13/e1_standards_map/`.

**Exercise 13.2 (M): What a software change triggers.** *Goal:* write a one-page brief, "What a
software change in your scanner triggers, regulatory-wise", for moving the acquisition PC from
Ubuntu 22.04 to Ubuntu 24.04, with no change to the DAQ's source code. *Time:* 2 hours. Files: `exercises/ch13/e2_change_brief/`.

**Exercise 13.3 (E, extra): Which class is it?** *Goal:* encode the MDR classification rules that
decide a PET scanner's class, and its software's, in a small Python model. *Time:* 45 minutes. Files: `exercises/ch13/e3_classification/`.

**Exercise 13.4 (M, extra): The vigilance clock.** *Goal:* turn the reporting deadlines of MDR
Article 87, 21 CFR 803 and the PSUR of Article 86 into tested code, and plan the reports for one
incident. *Time:* 1 hour. Files:
`exercises/ch13/e4_vigilance_clock/`.

## MiniDAQ milestone: an intended-use statement and a regulatory context page {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ has the first documents of a regulatory file, written as if it were the DAQ
software of a brain PET scanner, and a test that keeps them complete. **Start:** tag `ch12`.
**End:** tag `ch13`.
:::

1. Write `docs/regulatory/intended-use.md`: intended purpose, intended users, patient population,
   use environment, principle of operation, contraindications and limitations, data, and what
   MiniDAQ is not, with every product-specific statement marked as an assumption.
2. Write `docs/regulatory/regulatory-context.md`: the classes in the EU and the US and why, the
   pathways and quality system rules, the Swiss situation, the standards and editions with their
   harmonised status, where each document lives, post-market surveillance, and the open questions.
3. Add the standards map, `docs/regulatory/standards-map.dot` and its SVG.
4. Add `tools/check_regulatory.py` and the CTest test `docs.regulatory`.
5. Add the exercises 13.1 to 13.4.

**Definition of done.** `ci/run_all.sh` is green on all six presets; `docs.regulatory` passes and
fails when a section of the intended-use statement is removed; every statement about a regulation is
sourced in the chapter or marked *verify*; a colleague can answer from the two documents alone what
MiniDAQ is for, which class the scanner is in and why, and which documents of the regulatory file
exist yet. Tag `ch13`.

## Summary {.unnumbered}

- Regulation asks "how do you know?" and is answered with records. Regulations are law; standards
  are agreed ways to meet it; guidance explains how the regulator reads it.
- Under the MDR a brain PET scanner is class IIa by Rule 10, and its DAQ software takes the
  device's class (implementing rule 3.3); a PET/CT is IIb. A notified body audits and approves
  significant changes. The IEC 62304 safety class is a separate decision.
- In the US a PET scanner is class II under 21 CFR 892.1200, cleared by 510(k), with a Basic or
  Enhanced documentation level; the QMSR has incorporated ISO 13485 since February 2026.
- ISO 14971 is at the center of the standards map; Switzerland and the EU treat each other as
  third countries until an updated MRA applies.
- Serious incidents are reported within 2, 10 or 15 days in the EU, and 5 work or 30 calendar days
  in the US, from awareness. Findings return to the design through CAPA.

## Further reading {.unnumbered}

- Regulation (EU) 2017/745 on medical devices, consolidated version on EUR-Lex: Articles 2, 10,
  11, 15, 52, 83 to 88, and Annexes I, VIII and IX.
- MDCG 2019-11, "Guidance on qualification and classification of software in Regulation (EU)
  2017/745 and Regulation (EU) 2017/746", and MDCG 2021-24, "Guidance on classification of medical
  devices" (cite the current revision of each).
- MDCG 2020-1, "Guidance on Clinical Evaluation (MDR) / Performance Evaluation (IVDR) of Medical
  Device Software", March 2020; with Article 61 and Annex XIV of the MDR.
- IEC 60601-1:2005+A1:2012+A2:2020, clause 14 (programmable electrical medical systems); IEC
  60601-1-2:2014+A1:2020 (electromagnetic disturbances); IEC 82304-1:2016 (health software
  products).
