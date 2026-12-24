# Traffic recordings

Plain-text recordings for watch mode (`./ATCOS --watch <file>`). Make your own with
`./ATCOS --live --record <file>`. Recordings keep the data terms of their source, which
is named in the `# source` line.

## Format (ATCOS traffic v1)

Header lines start with `#`. The `ref` line is required: it is the centre of the
scope (usually the airport reference point).

```
# ref <name> <lat> <lon>
# source <attribution>
```

Every other line is one position report:

```
time icao24 callsign type lat lon altFt gsKt trackDeg vrateFpm
```

- `time` is in seconds. Any epoch works, because playback starts at the first report.
- `callsign` and `type` are `-` when unknown.
- Altitude is barometric, in feet. Ground speed is in knots. Track is true, in degrees.
  Vertical rate is in ft/min.

## egll-sample.txt

About 10 minutes of airborne traffic within 40 NM of London Heathrow. It was recorded
on 24 December 2026 from the [adsb.lol](https://adsb.lol) API, sampled every 5 s.
Aircraft on the ground are left out.

This data is made available under the
[Open Database License (ODbL) 1.0](https://opendatacommons.org/licenses/odbl/1-0/).
Source: adsb.lol.
