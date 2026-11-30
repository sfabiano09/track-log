/* Reads the "2026 Track Info Database" Excel sheet (one row per run) into run-history records for
   "Most similar Austin runs". Same rules as the converter used for the import files, so importing the
   Excel file directly or the converted file gives the same runs with the same ids (re-importing updates them).
   TLHistory.fromWorkbook(XLSX, arrayBuffer, fileName) -> { runs, skipped }. XLSX is SheetJS (vendor/xlsx.full.min.js). */
(function (root) {
  "use strict";
  // track codes in the "Track / Day" column
  const CODES = { GAI: "Gainesville", PHX: "Phoenix", POM: "Pomona", POM2: "Pomona", CON: "Charlotte", GEO: "Valdosta", CHI: "Joliet",
    MAR: "Budds Creek", EPP: "Epping", BRI: "Bristol", NOR: "Norwalk", SON: "Sonoma", SEA: "Seattle", BRA: "Brainerd", IND: "Indy",
    MIC: "Martin", ROC: "Rockingham", STL: "St. Louis", DAL: "Dallas", LAS: "Las Vegas" };
  // column (0 = A) -> field, for the columns that copy straight across
  const SIMPLE = { 6: "uv", 7: "solar", 8: "cc", 9: "air", 10: "track", 11: "slLoc", 12: "slKeg", 14: "k10", 15: "push", 16: "k60", 18: "k125",
    20: "sticky", 21: "k330", 22: "g330", 23: "nate", 25: "mph", 26: "notes", 27: "t60", 28: "t330", 29: "t660", 30: "fieldBestEt", 31: "fieldBestMph" };
  const isnum = s => /^-?\d+(\.\d+)?$/.test(s);
  const pad = n => String(n).padStart(2, "0");
  const serialDate = n => new Date(Date.UTC(1899, 11, 30) + Math.floor(n) * 864e5);

  function fromWorkbook(XLSX, buf, fileName) {
    const wb = XLSX.read(buf, { type: "array", cellNF: true, cellDates: false });
    const ws = wb.Sheets.Sheet1 || wb.Sheets[wb.SheetNames[0]];
    if (!ws || !ws["!ref"]) return { runs: [], skipped: ["The workbook has no data."] };
    const range = XLSX.utils.decode_range(ws["!ref"]);
    const cell = (r, c) => ws[XLSX.utils.encode_cell({ r, c })];
    const isDateCell = x => x && x.t === "n" && x.z && XLSX.SSF.is_date(x.z);
    // a cell as text, the way the converter writes it
    const txt = x => {
      if (!x || x.v == null) return "";
      if (isDateCell(x)) { const d = serialDate(x.v); return `${d.getUTCMonth() + 1}/${d.getUTCDate()}`; }   // a push of "5/7" Excel turned into a date
      if (typeof x.v === "number") return String(Number(x.v.toPrecision(6)));
      return String(x.v).trim();
    };
    const dateOf = x => {
      if (!x || x.v == null || x.v === "") return null;
      if (typeof x.v === "number") return serialDate(x.v).toISOString().slice(0, 10);
      const m = String(x.v).match(/(\d{4})-(\d{2})-(\d{2})/) || String(x.v).match(/(\d{1,2})\/(\d{1,2})\/(\d{2,4})/);
      if (!m) return null;
      return m[0].includes("-") ? m[0] : `${m[3].length === 2 ? "20" + m[3] : m[3]}-${pad(m[1])}-${pad(m[2])}`;
    };
    const timeOf = x => {
      if (!x || x.v == null || x.v === "") return "";
      if (typeof x.v === "number") { const mins = Math.round((x.v - Math.floor(x.v)) * 1440) % 1440; return `${pad(Math.floor(mins / 60))}:${pad(mins % 60)}`; }
      const m = String(x.v).match(/(\d{1,2}):(\d{2})\s*([AP]M)?/i); if (!m) return "";
      let h = +m[1]; if (m[3]) h = h % 12 + (/p/i.test(m[3]) ? 12 : 0); return `${pad(h)}:${m[2]}`;
    };
    const runs = [], skipped = [], seen = {};
    for (let r = range.s.r + 1; r <= range.e.r; r++) {
      const v = []; for (let c = 0; c < 32; c++) v.push(cell(r, c));
      if (v.every(x => txt(x) === "")) continue;
      const head = txt(v[0]).split(/\s+/), code = head[0] || "";
      if (!CODES[code]) { skipped.push(`row ${r + 1}: track code "${code}"`); continue; }
      const date = dateOf(v[1]); if (!date) { skipped.push(`row ${r + 1}: no date`); continue; }
      const tm = timeOf(v[2]), run = txt(v[3]), car = txt(v[5]);
      const key = `${date}-${tm.replace(":", "")}-${run}-${car}`.toLowerCase().replace(/ /g, "");
      seen[key] = (seen[key] || 0) + 1;
      const e = { id: "h-" + key + (seen[key] > 1 ? "-" + seen[key] : ""), source: "2026 Track Info Database", event: CODES[code],
        day: txt(v[0]).includes(" ") ? txt(v[0]).slice(txt(v[0]).indexOf(" ") + 1) : "", date, time: tm, run, lane: txt(v[4]), car };
      for (const [i, k] of Object.entries(SIMPLE)) {
        const s = txt(v[i]); if (!s || s === "-") continue;
        if ((k === "uv" || k === "solar") && !isnum(s)) { e.light = s; continue; }            // "Night", "Dusk"
        if ((k === "sticky" || k === "nate") && /^(X|YES)$/i.test(s)) continue;              // a check mark, not a reading
        e[k] = s;
      }
      let s = txt(v[13]);                               // SL STICKY: "90S" or a number; Inside/Outside; otherwise a grade
      if (s) { const m = s.match(/^(\d+(?:\.\d+)?)\s*S?$/i);
        if (m) e.slSticky = m[1]; else if (/^(inside|outside)$/i.test(s)) e.slSide = s; else e.slGrade = s; }
      s = txt(v[17]); if (s) e[isnum(s) ? "k80" : "g80"] = s;      // 80' ETC.: a number is the 80' KEG, otherwise a grade
      s = txt(v[19]); if (s) e.g125 = s;                           // "125' NATE" holds grades
      s = txt(v[24]); if (s) e[isnum(s) ? "et" : "outcome"] = s;   // ET: a time, or what happened (Smoke, Shake...)
      runs.push(e);
    }
    return { runs, skipped };
  }
  const api = { fromWorkbook, CODES };
  if (typeof module !== "undefined" && module.exports) module.exports = api; else root.TLHistory = api;
})(this);
