# The regulatory landscape for a PET scanner {#ch13}

::: box-why
The scanner your DAQ code runs in is a medical device on the European and US markets. A
regulation decides its class. The class decides who checks the design before it is sold. The
design must show, in documents others can read, that it is safe and does what it claims. You
will not file submissions yourself, but your requirements, tests, change requests and problem
reports are the evidence they are built from. This chapter gives you the map, and starts
MiniDAQ's first regulatory documents.
:::

**A day in the life.** Your faster merger halves the sorter's latency. In the review, the
quality engineer asks three questions. Which requirements does it touch? Has the risk analysis
been checked, since the merger decides which singles are late? Must the notified body hear of it
before release? The requirement IDs are in your tests. The risk owner notes that a late single is
now dropped two milliseconds earlier, and asks for a test that the counter still sees it. The
third question goes to regulatory affairs with your one-page impact analysis. By evening the
change is approved, with one new test and a note on why no notification was needed.

**Before you start.** Chapter 6 (architecture and decision records), Chapter 7 (the SOUP list and
the SBOM) and Chapter 12 (the run record and the patient-data boundary). No physics or C++ is needed
beyond that, and the exercises are in Python. Reading: about 3 hours. Exercises: 5 hours. Milestone:
2 hours.

## Why regulation shapes software

### The intuition

A regulator asks one question in many forms: *how do you know?* Does the scanner measure what it
claims? Did a software change break it? What went wrong in the field? "I tested it" is not enough:
the engineer leaves and the code changes. The answer must be in records someone else can read
years later: what the device is for, what it must do, how the design meets that, how it was
verified, what risks remain, and what happened after release.

So regulation is about process and evidence, hardly ever about code. It does not say "use a
bounded queue". It says the device must be safe, the software must follow a life cycle that
manages risk, and you must be able to show it. Your design decisions stay yours. The frame adds
the duty to make them deliberately, write them down, verify them and keep them under control.

### Regulations, standards and guidance

Three kinds of document make up the frame, and they bind in different ways.

- **Regulations are law.** The EU MDR, the US Federal Food, Drug, and Cosmetic Act with its
  rules in Title 21 of the Code of Federal Regulations, and the Swiss Medical Devices Ordinance
  apply whether or not anyone reads them. They say, mostly in general terms, what must be achieved
  and who is responsible.
- **Standards are agreed ways to meet the law.** ISO 13485, ISO 14971, IEC 62304 and the others
  are written by committees and are voluntary in principle. In the EU, a standard the Commission
  has *harmonised* gives a *presumption of conformity*: a device that meets it is presumed to meet
  the regulation's requirements it covers. In the US, FDA *recognizes* consensus standards, and a
  submission can declare conformity to them. In practice the main standards are expected either
  way, because they are the state of the art.
- **Guidance explains how the regulator reads the law.** FDA guidance and the EU's Medical Device
  Coordination Group (MDCG) documents are not binding. Departing from them needs a reason that
  convinces a reviewer.

A fourth kind lives inside the company: the quality management system's procedures, "how we do it
here". That is what you follow day to day (Chapter 16). Figure [](#fig-ch13-frame) puts the four together.

```{.figure #fig-ch13-frame src="book/figures/tikz/ch13/frame.tex" caption="The regulatory frame. Standards and guidance explain how to meet the law; the company's procedures say how it is done here; engineering records are the evidence." alt="Four stacked levels: regulations at the top, standards below them, QMS procedures, and engineering records at the bottom, each pointing up to the level it serves. Guidance sits beside the standards and points to the regulations." width="80%"}
```

### What the manufacturer owns

The obligations fall on the *manufacturer*, the legal entity that sells the device under its
name. It defines the intended purpose, keeps the technical documentation, runs the quality
management system, monitors the device and reports incidents. Each duty is met with engineering
work: requirements, designs, test reports, problem reports. For any document you write, ask which
obligation it serves.

## The EU Medical Device Regulation

### The shape of the regulation

Regulation (EU) 2017/745, the MDR, replaced the Medical Device Directive and has applied since
26 May 2021. It applies directly in every member state. It has ten chapters of articles (who must
do what) and seventeen annexes (the details). Five annexes matter most to a software lead:

| Annex | Content | Where you meet it |
|---|---|---|
| I | General safety and performance requirements (GSPR) | Every design input traces to them |
| II and III | Technical documentation, and post-market surveillance documentation | What your documents become part of |
| VIII | Classification rules | Why the scanner is class IIa |
| IX | Conformity assessment based on a quality management system and assessment of technical documentation | What the notified body audits |
| XIV | Clinical evaluation and post-market clinical follow-up | Where performance claims are justified |

### Annex I: the requirements a device must meet

Annex I lists the general safety and performance requirements. Its Chapter I is general: the
device must perform as intended and be safe; risks must be reduced as far as possible without
harming the benefit-risk ratio; risk management continues over the device's life. Chapter II
covers design and manufacture, and its section 17 is written for software. In short, it asks
that:

- electronic programmable systems, including software, are designed to ensure repeatability,
  reliability and performance in line with their intended use, and that a single fault condition
  is handled by appropriate means;
- software is developed and manufactured according to the state of the art, taking into account
  the principles of the development life cycle, risk management including information security,
  verification and validation;
- the minimum requirements on hardware, IT networks and IT security measures are set out,
  including protection against unauthorized access.

Read that list as a DAQ engineer:

- "Repeatability, reliability and performance" is the count-rate performance of Chapter 11 and
  the validation of Chapter 10.
- "A single fault condition" is Chapter 12's faulted run when an fsync fails.
- "State of the art ... life cycle ... risk management ... verification" is IEC 62304 and ISO
  14971. That is why they matter even where they are not harmonised.
- "Minimum requirements on ... IT networks" is the dedicated readout network that Chapter 9
  assumed and that the intended use must state.

Other sections reach software too. Chapter III of Annex I covers labels and instructions for use,
where software must be identifiable by its version (verify the exact requirement for your device).
The requirements on devices with a measuring function apply to any number the scanner reports.

### Classification

The class decides how much independent checking a device gets. The MDR has four classes, I, IIa,
IIb and III, and Annex VIII gives 22 rules for assigning them. Two of its implementing rules fix
the DAQ software's class before any software rule is read:

- *Implementing rule 3.3*: "Software, which drives a device or influences the use of a device,
  shall fall within the same class as the device. If the software is independent of any other
  device, it shall be classified in its own right."
- *Implementing rule 3.5*: if several rules, or several sub-rules of one rule, apply to the same
  device, the strictest rule and sub-rule resulting in the higher class apply.

The scanner is an active diagnostic device under Rule 10, which reads, in part: "Active devices intended for diagnosis and monitoring are classified as class IIa: ... if
they are intended to image in vivo distribution of radiopharmaceuticals". A PET scanner does
exactly that. Its last paragraph puts "active devices intended to emit ionizing radiation and
intended for diagnostic or therapeutic radiology", and devices that control or monitor them, in
class IIb. A PET scanner emits no radiation of its own; the radiopharmaceutical does.

### A worked example: three scanners and their software

Apply the rules to three devices.

1. **A dedicated brain PET scanner.** Rule 10, "image in vivo distribution of
   radiopharmaceuticals": class IIa. No other rule gives more.
2. **Its DAQ software.** It drives the scanner, so implementing rule 3.3 gives it the scanner's
   class: IIa. Rule 11, the software rule, classifies software in its own right, which this
   software is not.
3. **A PET/CT scanner.** Rule 10 applies twice: the PET part images radiopharmaceuticals (IIa),
   the CT part emits ionizing radiation for diagnosis (IIb). Implementing rule 3.5 takes the
   stricter: IIb. By rule 3.3 its DAQ software is IIb too, though it is the same kind of code.

The class belongs to the device, not the code. It is also not the IEC 62304 software safety class
(A, B or C) of Chapter 14. Exercise 13.3 encodes these rules in a small model.
Figure [](#fig-ch13-classes) draws the three cases.

```{.figure #fig-ch13-classes src="book/figures/tikz/ch13/classes.tex" caption="The worked classification example. The class follows the device: the same DAQ software is class IIa in a PET scanner and IIb in a PET/CT." alt="Two rows. A brain PET scanner goes through Rule 10 to class IIa, and its DAQ software inherits IIa by implementing rule 3.3. A PET/CT scanner gets IIa for the PET part and IIb for the CT part, rule 3.5 takes the stricter IIb, and its DAQ software inherits IIb." width="100%"}
```

Standalone software is different. Reconstruction or quantification software sold on its own, for
several manufacturers' scanners, is classified by Rule 11:

- class IIa if it provides information used for diagnostic decisions;
- IIb if such a decision can cause a serious deterioration of health;
- III if it can cause death or an irreversible deterioration.

MDCG 2019-11 explains which software is a medical device and how Rule 11 applies. MDCG guidance is
revised from time to time, so cite the current revision.

### Conformity assessment and the CE marking

Before a device carries the CE marking, its conformity must be assessed. For class I, the
manufacturer declares it alone (with exceptions). From class IIa upward, a *notified body* takes
part: an independent organization designated by a member state, listed in the EU's NANDO
database, that audits the manufacturer and the device.

For class IIa the usual route is Annex IX. The notified body audits the quality management system
(in practice against ISO 13485) and assesses the technical documentation of representative
devices (Article 52(6); verify the route your notified body applies). It then:

- issues certificates;
- carries out surveillance audits, including unannounced ones;
- assesses and approves, before implementation, any planned substantial change to the quality
  management system or the range of devices it covers (Annex IX, section 2.4).

Section 4.10 adds the approval of each change that could affect safety and performance, for
class III devices and for the class IIb implantable devices that Article 52(4) names, whose
technical documentation gets its own certificate. The manufacturer then draws up the EU
declaration of conformity and affixes the CE marking with the notified body's number.

For you, the notified body is concrete. Its auditors trace samples from requirement to test.
Its reviewers read the software documentation. Its change procedure decides whether your next
release ships on time, which makes change impact analysis (Exercise 13.2) an engineering skill.

### Economic operators, people and registration

- **Authorized representative.** A manufacturer outside the EU must appoint one inside it
  (Article 11). Since May 2021 that includes Swiss manufacturers (see "Switzerland" below).
- **Person responsible for regulatory compliance.** Every manufacturer has at least one, with
  defined qualifications (Article 15). Among other things, this person makes sure the technical
  documentation is current and vigilance obligations are met.
- **Unique device identification (UDI).** Devices carry a UDI on the label and in the database.
  For software, the UDI rules decide which changes need a new identifier (Annex VI, Part C,
  section 6.5).
- **EUDAMED.** The European database on medical devices. Its first four modules became mandatory
  in 2026 (dates in the table below): actor registration, UDI and device registration, notified
  bodies and certificates, and market surveillance.

### The 2025 reform proposal

After hard first years, the MDR's application was postponed by a year in 2020, and Regulation
(EU) 2023/607 extended the transition for devices certified under the old directives. On 16
December 2025 the Commission proposed a targeted revision of the MDR and the in vitro diagnostic
regulation. Among other things it would:

- replace the five-year limit on certificate validity with continuous surveillance;
- adjust classification rules, including Rule 11;
- change notified body procedures;
- lengthen the general serious-incident reporting deadline.

Until it applies, plan to the regulation in force. Its state is in the table.

| Dated fact (EU) | Status at the time of writing (start of December 2026) |
|---|---|
| EUDAMED, first four modules | Mandatory on 28 May 2026, six months after Commission Decision (EU) 2025/2371 of 26 November 2025 was published, under the gradual roll-out of Regulation (EU) 2024/1860. Devices already on the market registered by 28 November 2026; notified bodies enter earlier certificates by 28 May 2027. Check the Commission's EUDAMED pages. |
| MDR reform, file 2025/0404(COD) | Parliament's public health committee adopted its report on 3 December (trade press); plenary vote pending; the Council settling its general approach (a Council document of 27 November 2026 carries member states' statements); negotiations not started, so adoption before 2027 is unlikely. Check the legislative file. |

::: box-mistakes
- **Confusing the MDR class with the IEC 62304 safety class.** The first is the device's, from
  Annex VIII. The second is each software item's, from the risk analysis. A class IIa scanner
  can contain class C software items.
- **Classifying the code instead of the device.** The same sorter is IIa in a PET scanner and
  IIb in a PET/CT.
- **Treating "not harmonised" as "not required".** A standard that gives no presumption of
  conformity is still the state of the art that Annex I asks for, and notified bodies expect it.
- **Assuming the notified body only looks at documents.** Auditors sample records: a test
  report, a code review, a problem report, a change request. If yours do not exist, the
  documents above them are not evidence.
- **Planning a release without the change procedure.** A change that needs the notified body's
  approval cannot ship until it has it. Find out early.
:::

## The United States

### Classification and pathways

The US classifies devices by type, not by rules. Each device type has a classification regulation
in 21 CFR parts 862 to 892. Its class (I, II or III) decides the pathway to the market:

- **Premarket notification, 510(k).** For most class II devices. The manufacturer shows that the
  device is *substantially equivalent* to a legally marketed *predicate*: the same intended use,
  and the same technology or differences that raise no new questions of safety and
  effectiveness. FDA clears the device; it does not "approve" it.
- **De Novo.** For a novel device of low to moderate risk with no predicate. If granted, the
  device type gets a new classification regulation, and the device can be a predicate for later
  510(k)s.
- **Premarket approval, PMA.** For class III devices. The manufacturer shows safety and
  effectiveness with valid scientific evidence, usually clinical data, and FDA approves it.

PET scanners are "emission computed tomography systems" under 21 CFR 892.1200, class II, product
code KPS, and reach the market by 510(k). Dedicated brain PET scanners are cleared the same way;
PET/CT systems add a second product code for the CT. Your device's entry in FDA's public 510(k)
database names its predicate and indications for use; read it early. Figure [](#fig-ch13-routes) puts the two routes side by side.

```{.figure #fig-ch13-routes src="book/figures/tikz/ch13/routes.tex" caption="Routes to market for a PET scanner: the EU's Annex IX conformity assessment and the US 510(k)." alt="Two horizontal flows. EU: quality management system, technical documentation, notified body audit, declaration of conformity, CE marking with the notified body number, with a loop back for surveillance audits. US: QMSR, a predicate device, the 510(k), FDA review and clearance; a note names De Novo and PMA." width="95%"}
```

### What a submission says about software

FDA's guidance "Content of Premarket Submissions for Device Software Functions" (June 2023)
replaced the 2005 guidance and its "level of concern". A submission now has one of two
*documentation levels*:

- **Enhanced**, when a failure or flaw of any device software function could present a
  hazardous situation with a probable risk of death or serious injury, before risk controls are
  applied;
- **Basic**, otherwise.

The level decides how much detail goes into the submission, not how carefully the software is
developed; the same life cycle is expected either way. The software section contains:

- a documentation level evaluation and a software description;
- the risk management file;
- the software requirements specification;
- the architecture with diagrams, and the software design specification (Enhanced);
- the development, configuration management and maintenance practices;
- test documentation, a version history, and the unresolved anomalies with their assessment.

FDA states that conformity to IEC 62304 can support several of these, and lists them per level.

Read that list as your backlog. A good DAQ team produces every item as a by-product: the
requirements of Chapter 14, the risk file of Chapter 15, the architecture of Chapter 6, the CI
evidence of Chapter 20.

### The quality system: QMSR

Since 2 February 2026 the US quality system regulation, 21 CFR 820, is the Quality Management
System Regulation (QMSR). It incorporates ISO 13485:2016 by reference, with some FDA additions
and definitions. A company with a working ISO 13485 system is therefore close to the US requirements. FDA
inspects; it does not certify.

### After clearance: changes

A cleared device that changes may need a new 510(k). FDA's guidance "Deciding When to Submit a
510(k) for a Software Change to an Existing Device" (2017) asks a series of questions:

- Is the change only to strengthen cybersecurity, or only to restore the cleared specification?
- Does it introduce or change a cause of harm, or a risk control for a hazardous situation that
  could cause significant harm?
- Could it significantly affect clinical functionality or performance?

A documented "no new 510(k)" decision is a normal outcome; an undocumented one is an inspection
finding. For machine-learning functions, FDA also accepts predetermined change control plans
cleared in advance.

### Cybersecurity and reports

Since 2023, section 524B of the FD&C Act covers *cyber devices*: devices with software that can
connect to the internet and could be vulnerable. Their submissions include a plan for monitoring
and addressing vulnerabilities, a software bill of materials and evidence of secure design. FDA's
premarket cybersecurity guidance says what it expects. It was final in 2023, updated in June 2025
and revised in February 2026 for the QMSR. Chapter 17 covers this.

After the market, 21 CFR 803 requires *medical device reports*:

- within 30 calendar days of becoming aware that a device may have caused or contributed to a
  death or serious injury, or malfunctioned in a way likely to cause one if it recurred;
- within 5 work days when remedial action is needed to prevent an unreasonable risk of
  substantial harm, or when FDA asks.

A foreign manufacturer also registers its establishment, lists its devices and names a US agent
(21 CFR 807).

::: box-mistakes
- **Saying "FDA approved" for a 510(k).** A 510(k) device is cleared; approval is the PMA's
  word. Marketing material and résumés get this wrong.
- **Choosing the documentation level to reduce the paperwork.** The level follows from the risk
  before controls. A Basic submission for software whose failure could seriously injure is a
  deficiency letter.
- **Treating the SBOM as a document for Chapter 17 only.** For a cyber device it is part of the
  submission, and it must match the shipped software.
- **No record for a "no new 510(k)" decision.** The decision is fine; the missing reasoning is
  the finding.
:::

## The standards map

### The documents and their roles

Nine standards and one technical report do most of the work for a PET scanner's software.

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

The key difference is between a *quality management system* standard and a *life-cycle*
standard. ISO 13485 describes the organization: documents, training, purchasing, complaints,
design. It says nothing specific about software. IEC 62304 describes the processes for software:
what to plan, which activities each safety class needs, what to record. IEC 62304 assumes a quality management
system around it and points to ISO 13485 as one way to have it. ISO 13485 does not require IEC
62304, but an auditor checking software development will look for something equivalent.

### How they depend on each other

```{.dot include="book/src/diagrams/ch13-standards.dot" caption="The standards map. An arrow reads \"depends on\": requires is a normative reference, references an informative one, presumption the effect of harmonisation, guidance a technical report explaining a standard. Editions as of 2026." width="100%"}
```

The arrows show what you cannot do alone:

- IEC 62304 requires a risk management process that complies with ISO 14971. A software team
  cannot meet IEC 62304 without the risk file of Chapter 15.
- IEC 60601-1 applies ISO 14971 to the whole electrical system and, for programmable systems,
  makes IEC 62304's life cycle apply.
- IEC 62366-1 finds use-related hazards and feeds them to ISO 14971.
- IEC 81001-5-1 adds security activities to IEC 62304's life cycle, with a process borrowed from
  IEC 62443-4-1.

ISO 14971 sits in the middle: almost everything depends on it, and it depends on nothing but the
organization. Verify each arrow against clause 2, "Normative references", of the editions you work
to.

### The device around the software, and the clinical evaluation

The software evidence ends up in documents about the whole scanner, written to standards you
should know by name.

- **IEC 60601-1, clause 14.** A PET scanner is medical electrical equipment, and its computers and
  software make it a *programmable electrical medical system* (PEMS). Clause 14 asks for a
  documented PEMS life cycle, risk management of its programmable parts, requirements, an
  architecture, and system-level verification and validation. Since the first amendment (2012),
  it also makes clauses 4.3, 5, 7, 8 and 9 of IEC 62304 normative for the software. Your IEC 62304
  file is therefore evidence for the scanner's IEC 60601-1 report, and the test laboratory reads it
  as such.
- **IEC 60601-1-2.** The collateral standard on electromagnetic disturbances (2014, amended in
  2020) sets the immunity and emission tests the scanner passes while keeping its essential
  performance. If that performance is stated in counts, such as no coincidence lost without
  notice, the test laboratory sees it through the DAQ's counters and integrity verdict
  (assumption: confirm with team which essential performance your scanner declares).
- **IEC 82304-1.** Standalone software on a general computing platform, such as reconstruction
  software, is a health software product. IEC 82304-1:2016 sets its product-level requirements
  (product requirements, product validation, identification and accompanying documents, duties
  after release) and relies on IEC 62304 for the life cycle. MiniDAQ, part of a scanner, falls
  under IEC 60601-1 instead.

All of it feeds the *clinical evaluation* that every device has under the MDR (Article 61 and
Annex XIV, Part A). It is a continuous process that appraises clinical data to show the device is
safe, performs, and delivers its claimed benefit. MDCG 2020-1 (March 2020), the MDCG's guidance on medical
device software, divides the evidence into three parts:

- a valid clinical association between the software's output and the clinical condition;
- the technical performance: the software produces its intended output reliably and accurately;
- the clinical performance: the output supports the intended purpose and brings the benefit.

Verification and validation at unit, integration and system level are evidence of technical
performance. For software that drives a device, as MiniDAQ drives the scanner, the clinical
evidence is the device's; MiniDAQ's tests, count-rate performance and integrity verdict feed the
scanner's technical performance. Two consequences reach you. A clinical claim must be in the
clinical evaluation before the labeling, and intended use, labeling and safety classification
must agree (Chapter 14). And a number from your test report may be quoted in the clinical
evaluation report, so it must trace to its version and conditions.

### Harmonised, recognized and in force

The MDR's harmonised list changes with each decision amending Implementing Decision (EU)
2021/1182. FDA's database of recognized consensus standards lists IEC 62304, ISO 14971 and others
with their recognized editions. Until a new IEC 62304 is out, auditors expect the 2006+A1:2015
edition. The table gives the state at the time of writing. Figure [](#fig-ch13-timeline) collects
the chapter's dates on one line.

| Standard or list | State at the time of writing (2026) |
|---|---|
| MDR harmonised list | Four amending decisions in 2026, the last of 9 November 2026. Listed: EN ISO 13485:2016 and EN ISO 14971:2019, each with its 2021 amendment; Implementing Decision (EU) 2026/1231 of 11 June 2026 added EN 60601-1:2006 with amendment A13:2024. EN 62304, EN 62366-1 and EN IEC 81001-5-1 still not harmonised. Check the Commission's summary list. |
| IEC 62304 second edition | Would cover health software in general and replace the three safety classes with two levels of process rigor. Still a committee draft in 2026; reports of the IEC project plan forecast publication for late 2028, then a transition period. Check the IEC project page (details in Chapter 14). |
| IEC 81001-5-1 | Interpretation sheet published in December 2025; a [second edition]{.idx key="IEC 81001-5-1!second edition"} is being drafted. |

```{.figure #fig-ch13-timeline src="book/figures/tikz/ch13/timeline.tex" caption="Dates a software lead works with, as of November 2026. Hollow markers are forecasts, not yet in force; check each before you rely on it." alt="A timeline from 2006 to 2029 with labelled markers: IEC 62304 in 2006 and its amendment in 2015, ISO 13485 in 2016, the MDR adopted in 2017 and applying in 2021, ISO 14971 in 2019, IEC 81001-5-1 at the end of 2021, FDA software guidance and section 524B in 2023, the MDR reform proposal at the end of 2025, the QMSR with the revised FDA cybersecurity guidance and EUDAMED and swissdamed mandatory, all in 2026, and, hollow, the new EU-Swiss MRA, signed in 2026, applying and the second edition of IEC 62304 forecast later." width="100%"}
```

## Switzerland

Switzerland is not in the EU, and since May 2021 that has mattered for medical devices. The
Medical Devices Ordinance (MedDO, SR 812.213), under the Therapeutic Products Act, follows the MDR
closely; Swissmedic is the competent authority. Until 2021 the EU-Swiss mutual recognition
agreement (MRA) let devices certified on either side circulate freely. It was not updated when the
MDR began to apply, so the two sides now treat each other as third countries for medical devices.

- **Into Switzerland.** Switzerland unilaterally accepts CE marking and EU notified body
  certificates. EU devices need a Swiss authorized representative (CH-REP) on the label.
- **Into the EU.** A Swiss manufacturer is a third-country manufacturer. It needs an EU authorized
  representative on the label, an EU notified body for the CE marking, and EUDAMED registration.

Three developments are worth following; each may have moved since this was written.

| Development | Status at the time of writing |
|---|---|
| swissdamed registration | Mandatory for new devices from 1 July 2026; for devices already on the market by 31 December 2026. |
| Updated MRA | Signed on 2 March 2026 in the wider EU-Swiss package. Being ratified: in the EU by the Parliament and the Council, in Switzerland by Parliament and probably a referendum. No date of application; late 2027 is the earliest observers expect. |
| Motion 20.3211 (FDA-cleared devices) | On 30 April 2025 the Federal Council decided that private bodies would check them in a simplified conformity assessment that takes account of the FDA's review. Ordinance changes still in preparation; until they apply, an FDA clearance gives no access to the Swiss market. |

## After the market

### Post-market surveillance

Under the MDR the manufacturer watches a device for its whole life, with a post-market
surveillance system and plan proportionate to the risk class (Articles 83 and 84). It analyzes
complaints, service reports, literature, registries and field data. For class IIa and above, the results go into
a periodic safety update report (PSUR, Article 86), which the notified body reviews. It is updated
at least every two years for class IIa and every year for IIb and III. For class I, a post-market
surveillance report is updated when necessary (Article 85). The findings flow back into the risk
management file, the clinical evaluation and the design.

### Vigilance

An *incident* is a malfunction or deterioration of a device, an inadequacy of its information,
or an undesirable side effect. A *serious incident* is one that
"directly or indirectly led, might have led or might lead to" a death, a temporary or permanent
serious deterioration of someone's health, or a serious public health threat (Article 2). Note
"might have led": no harm needs to have happened. The manufacturer reports serious incidents to
the competent authority where they occurred. It reports immediately after establishing a causal
relationship, or that one is reasonably possible, and at the latest (Article 87):

| Situation | Deadline from awareness |
|---|---|
| Serious public health threat | 2 days |
| Death or unanticipated serious deterioration of health | 10 days |
| Any other serious incident | 15 days |

An incomplete first report may be completed later. Non-serious incidents are not reported one by
one, but a significant increase in their frequency or severity is, by *trend reporting* (Article
88). When the manufacturer acts in the field to
reduce a risk (a software update, a modification, a recall, advice to users), that is a *field
safety corrective action*, announced in a field safety notice.

### A worked example: the missing quarter

On Thursday 7 January 2027 a hospital in Germany reports a problem. An acquisition ended normally,
but the reconstruction looked noisy. The physicist found that a quarter of the coincidences
expected for the activity were missing from the list-mode file. The scan had already been read as
normal. Walk through what happens.

1. **Is it a serious incident?** A normal read of a scan missing a quarter of its data might have
   led to a missed diagnosis: a possible serious deterioration of health. It is assessed as a
   potential serious incident, though nobody knows yet whether harm occurred. Your procedure
   decides, not your opinion of the bug; when in doubt, report within the deadline.
2. **Which clock?** No death and no known serious deterioration: the 15-day clock, from the day
   the manufacturer became aware. The report to the German authority is due by 22 January 2027.
3. **The US.** If the same software runs in the US, the event is assessed under 21 CFR 803. A
   malfunction likely to contribute to a serious injury if it recurred is a 30-day report, due 6
   February. If a field action is needed to stop the use of affected scanners, the five-day report
   applies: due Thursday 14 January.
4. **The engineering question.** Where were the coincidences lost? Chapter 12's run record holds
   the counters of the link, the sorter and the writer. If a stage counted the loss, the question
   is why nobody saw it: a question about alarms. If no stage counted it, a risk control failed
   silently, the most serious finding. Either way, the investigation relies on what the DAQ
   recorded at the time.

Exercise 13.4 turns the clocks into code and asks you to write this plan.
Figure [](#fig-ch13-clocks) shows the three clocks together.

```{.figure #fig-ch13-clocks src="book/figures/tikz/ch13/clocks.tex" caption="The missing quarter as reporting clocks. All of them start at awareness, not when the investigation ends." alt="Timeline from 7 January to 6 February 2027 with three bars from the day of awareness: the EU 15-day serious-incident report due 22 January, the US five-work-day report due 14 January if remedial action is needed, and the US 30-day report due 6 February." width="100%"}
```

### CAPA and the way back to the code

Problems found after release, and serious ones before, go into the *corrective and preventive
action* (CAPA) process: find the root cause, correct it, check the correction, and look for the
same cause elsewhere. A resulting software change goes through IEC 62304's maintenance process
and change control, with impact analysis, verification and, if significant, notification.
Chapter 16 shows how to write a CAPA. Here, the point is the loop: field data returns to the
design, whose records must be good enough to find the cause. Figure [](#fig-ch13-loop) draws the loop.

```{.figure #fig-ch13-loop src="book/figures/tikz/ch13/loop.tex" caption="The post-market loop. Field data returns to the design through vigilance, CAPA and a maintenance release." alt="A cycle of five boxes: device in the field, post-market surveillance, vigilance, CAPA, and maintenance release back to the field, around a central box for the risk file, clinical evaluation and design." width="70%"}
```

### What the DAQ gives post-market surveillance

The DAQ sees every event, so it can record cheaply, at the time, the facts an investigation
needs months later. MiniDAQ already
records the configuration in every list-mode file, the run record with every stage's counters,
the audit trail of control commands, and the `simulated` flag. Each is a design decision that
serves a regulatory obligation, and each should trace to the requirement it meets.

::: box-mistakes
- **Waiting for the root cause before reporting.** The clock starts when the manufacturer
  becomes aware, not when the investigation ends. Report on time, then complete.
- **"No patient was harmed, so it is not serious."** The definition includes incidents that
  might have led to harm.
- **Fixing it quietly.** A software change made to correct a field problem is a CAPA outcome
  and may be a field safety corrective action. It needs the records, not only the commit.
- **Logs nobody can read later.** A counter without a timestamp, a run without its
  configuration or a log rotated after a day cannot answer an investigator's question.
:::

## MiniDAQ's regulatory file

MiniDAQ is a learning project, not a medical device. From this chapter on it carries a
regulatory file written *as if* it were a brain PET scanner's DAQ software, because requirements
and risks are easier to learn against a definite product. The file lives in `docs/regulatory/`,
and this chapter starts it with three documents.

**The intended-use statement** (`intended-use.md`) says what MiniDAQ is for, who uses it, for
which patients and where, how it works and what it is not. Everything else traces back to it. Its
most important sentence limits it: MiniDAQ produces no image and no diagnostic information; its
outputs are inputs to reconstruction, calibration and quality control. That sentence decides, for
example, that a lost coincidence is a hazard through the image it degrades, which Chapter 15
follows.

**The regulatory context** (`regulatory-context.md`) places the scanner in the three markets: its
class and why, the pathways, the standards and editions applied, where each document of the file
lives, what the DAQ gives post-market surveillance, and the open questions. Every fact about a
regulation is marked *verify*, because they change.

**The standards map** (`standards-map.dot` and its SVG): the figure above, and Exercise 13.1's
solution.

The test `docs.regulatory` (`tools/check_regulatory.py`) keeps them honest:

- the intended-use statement has every section a reviewer looks for, and says MiniDAQ is not a
  medical device;
- every relative link in the regulatory documents resolves;
- the SVG contains every node of its source;
- the map agrees with the exercise's solution.

It is the same idea as a trace matrix: a document the build checks stays true longer than one
nobody checks.

::: box-regulated
What the regulatory landscape means for your daily work as a DAQ engineer:

- **Every design input traces to something.** A requirement for the sorter traces to the
  intended use, to a general safety and performance requirement of Annex I, or to a risk
  control. A requirement that traces to nothing is a preference.
- **Write for the auditor who arrives in three years.** Requirements, designs, test reports and
  change records must stand alone, name versions and say why.
- **Every change has an impact analysis.** Which requirements, which risks, which verification,
  and whether the notified body or the FDA must hear about it. You prepare it; regulatory
  affairs and the change control board decide.
- **Field problems come back to you.** Complaint investigations need the data the DAQ recorded.
  Design the counters and records for that day.
- **The standards have editions.** Know which ones the technical documentation claims, and do
  not quote from memory a clause your organization's copy does not contain.
:::

::: box-askteam
1. Which notified body certifies your scanner, by which conformity assessment route, and how
   does its change notification procedure work for software releases? Who is the EU authorized
   representative?
2. Which documentation level did your scanner's FDA submission use for software, and which
   predicate device did the 510(k) cite?
3. What are the IEC 62304 safety classes of the DAQ's software items, and where is the argument
   written down?
4. Which editions of IEC 62304, ISO 14971 and IEC 81001-5-1 does the technical documentation
   claim, and who decides when to move to a new one?
5. How do field complaints reach the software team, and what data from the scanner does an
   investigation usually need? Has a DAQ problem ever been a vigilance case?
:::

## Exercises {.unnumbered}

**Exercise 13.1 (E): The standards map.** *Goal:* draw, as one Graphviz diagram, how the regulations
and standards that apply to a PET scanner's software depend on each other, with labeled arrows for
"requires", "references", "presumption" and "guidance". *Time:* 45 minutes. The starter, the
acceptance tests and the hints are in `exercises/ch13/e1_standards_map/`.

**Exercise 13.2 (M): What a software change triggers.** *Goal:* write a one-page brief, "What a
software change in your scanner triggers, regulatory-wise", for moving the acquisition PC from
Ubuntu 22.04 to Ubuntu 24.04, with no change to the DAQ's source code. *Time:* 2 hours. The starter,
the acceptance tests and the hints are in `exercises/ch13/e2_change_brief/`.

**Exercise 13.3 (E, extra): Which class is it?** *Goal:* encode the MDR classification rules that
decide a PET scanner's class, and its software's, in a small Python model. *Time:* 45 minutes. The
starter, the acceptance tests and the hints are in `exercises/ch13/e3_classification/`.

**Exercise 13.4 (M, extra): The vigilance clock.** *Goal:* turn the reporting deadlines of MDR
Article 87, 21 CFR 803 and the PSUR of Article 86 into tested code, and plan the reports for one
incident. *Time:* 1 hour. The starter, the acceptance tests and the hints are in
`exercises/ch13/e4_vigilance_clock/`.

## MiniDAQ milestone: an intended-use statement and a regulatory context page {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ has the first documents of a regulatory file, written as if it were the DAQ
software of a brain PET scanner, and a test that keeps them complete. **Start:** tag `ch12`.
**End:** tag `ch13`.
:::

1. Write `docs/regulatory/intended-use.md`: intended purpose, intended users, patient
   population, use environment, principle of operation, contraindications and limitations,
   data, and what MiniDAQ is not, with every product-specific statement marked as an
   assumption.
2. Write `docs/regulatory/regulatory-context.md`: the scanner's and the software's class in the
   EU and the US and why, the pathways and quality system rules, the Swiss situation, the
   standards and editions applied with their harmonised status, where each document of the file
   lives, what the DAQ gives post-market surveillance, and the open questions.
3. Add the standards map, `docs/regulatory/standards-map.dot` and its SVG.
4. Add `tools/check_regulatory.py` and the CTest test `docs.regulatory`.
5. Add the exercises 13.1 to 13.4.

**Definition of done.** `ci/run_all.sh` is green on all six presets; `docs.regulatory` passes and
fails when a section of the intended-use statement is removed; every statement about a
regulation in the two documents is either sourced in the chapter or marked *verify*; a colleague
who has not read this chapter can answer from the two documents alone: what MiniDAQ is for, which
class the scanner is in and why, and which documents of the regulatory file exist yet. Tag `ch13`.

## Summary {.unnumbered}

- Regulation asks "how do you know?" and is answered with records.
- Regulations are law; standards are agreed ways to meet it (harmonised ones give presumption of
  conformity); guidance explains how the regulator reads the law.
- Under the MDR a brain PET scanner is class IIa by Rule 10; its DAQ software takes the device's
  class by implementing rule 3.3. A PET/CT is IIb.
- From class IIa upward a notified body audits the quality system, assesses the technical
  documentation and approves significant changes. Annex I, section 17 is written for software.
- In the US a PET scanner is class II under 21 CFR 892.1200, cleared by 510(k). The 2023 software
  guidance sets a Basic or Enhanced documentation level. The QMSR has incorporated ISO 13485 since
  February 2026.
- ISO 14971 is at the center of the standards map; IEC 62304 only references ISO 13485; IEC
  81001-5-1 extends IEC 62304.
- The device's MDR class and each software item's IEC 62304 safety class are separate decisions.
- Since 2021 the EU treats Swiss manufacturers as third-country manufacturers. Switzerland accepts
  CE marking unilaterally; an updated MRA is not expected before late 2027.
- Serious incidents are reported within 2, 10 or 15 days in the EU, and 5 work or 30 calendar days
  in the US, counted from awareness. Findings return to the design through CAPA.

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
