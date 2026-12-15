// Small built-in dataset for offline/offline-first simulator testing (Phase 1).
// The real, complete station database is generated in Phase 2 (scripts/gen_stations.py)
// as data/stations.json. This file intentionally stays small and hand-written.
export const DEMO_SCENARIOS = [
  {
    station: "TIMES SQ-42 ST",
    arrivals: [
      { route: "1", destination: "VAN CORTLANDT PARK", direction: "UPTOWN", minutes: 2 },
      { route: "2", destination: "WAKEFIELD-241 ST", direction: "UPTOWN", minutes: 7 },
      { route: "3", destination: "NEW LOTS AV", direction: "DOWNTOWN", minutes: 11 },
    ],
  },
  {
    station: "ATLANTIC AV-BARCLAYS CTR",
    arrivals: [
      { route: "N", destination: "ASTORIA-DITMARS BLVD", direction: "UPTOWN", minutes: 0 },
      { route: "Q", destination: "96 ST-2 AV", direction: "UPTOWN", minutes: 5 },
      { route: "B", destination: "BEDFORD PARK BLVD", direction: "UPTOWN", minutes: 14 },
    ],
  },
  {
    station: "JACKSON HTS-ROOSEVELT AV",
    arrivals: [
      { route: "7", destination: "FLUSHING-MAIN ST", direction: "", minutes: 3 },
      { route: "E", destination: "WORLD TRADE CENTER", direction: "DOWNTOWN", minutes: 9 },
      { route: "F", destination: "CONEY ISLAND-STILLWELL AV", direction: "DOWNTOWN", minutes: 16 },
    ],
  },
  {
    station: "FULTON ST",
    arrivals: [
      { route: "A", destination: "FAR ROCKAWAY-MOTT AV", direction: "DOWNTOWN", minutes: 1 },
      { route: "C", destination: "EUCLID AV", direction: "DOWNTOWN", minutes: 6 },
      { route: "J", destination: "JAMAICA CENTER-PARSONS/ARCHER", direction: "", minutes: 20 },
    ],
  },
];
