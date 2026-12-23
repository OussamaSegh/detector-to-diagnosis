# Part IX: Beyond the acquisition: the hospital, the team and the tools {.part}

Part IX (three chapters) looks outward from MiniDAQ. Parts I to VIII built the data acquisition
system and the evidence around it. They ended with an image in a file that only MiniDAQ's own tools
can read. A team of one wrote it, with tools the book took for granted. A scanner's software lives in
a hospital. A team writes it, more and more often with an AI assistant at the engineer's side.

- **Chapter 35** carries the image the rest of the way: a series of DICOM objects that a picture
  archive (PACS) can store and any viewer can read, sent over the network with the archive's own
  protocol, through a queue that loses nothing. Three hazards live here that no earlier
  chapter could have. An image can be filed under the wrong patient. Its values or positions can
  be read differently from what the reconstruction made. A series can arrive incomplete.
- **Chapter 36** is about the team: Git and the workflow of a regulated team, from branches and
  commits to review and the record that every change leaves, with a tool that checks a range of
  commits against the project's rules.
- **Chapter 37** is about the tools that now write code with you: AI-assisted coding for
  medical-device software, drawn from how this book and MiniDAQ were built and checked, and what a
  regulated process asks of a change an assistant wrote.

Part XIII returns to the team from the side of its people: writing and speaking across
disciplines, and working in a small regulated team.
