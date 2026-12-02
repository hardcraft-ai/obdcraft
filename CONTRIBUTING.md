# Contributing

Contributions are welcome: decoders and skills for a car you own, ports to other hardware, fixes, measurement reports.

## Read only

The default firmware passes diagnostic services that read and nothing else. A contribution that makes the default
build write to a control unit (coding, programming, actuator tests, clearing adaptations) will not be merged. What you
build in your own fork is your decision and your responsibility.

## Original work only

Everything in this repository must be original work, written by you or by your AI assistant, and released under the
licences in [README.md](README.md#licences). Nothing copyrighted by someone else is added, even in part.

Not allowed in the repository:

- Service manuals, manufacturer diagnostic data (description files, parameter databases), standards documents,
  datasheets or application notes, in any form: files, screenshots, copied text, copied tables.
- Code or definition files from vendors, from closed-source diagnostic tools or from other projects, including files
  converted to another format.
- Captured data from a car that is not yours to share, and anything that identifies a car or a person: identification
  numbers, positions, trip logs.

Allowed:

- Facts: identifiers, request and response formats, scaling, timings, pin numbers. Facts are not protected by
  copyright, but the way a document presents them is. Learn the fact, then write it down in your own words and in this
  repository's own structure. Say how you learned it: measured on your own car, or read from a named source.
- References: name the source and link to it. Do not copy it.
- Make and model names, only to say which car a decoder or a result is for.

Open-source dependencies are used under their own licences and are not copied into the repository. Every source file
starts with an SPDX licence identifier.

## Pull request checklist

- [ ] Only original work; sources listed as references.
- [ ] Nothing that writes to a control unit in the default build.
- [ ] No personal or vehicle-identifying data.
- [ ] Tested on hardware (say which car and which adapter), or marked as an AI draft.
