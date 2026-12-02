# Changelog

## 1.0.13
- **Mode 2 (Strict Customs Confiscation):** Confiscated parcels now convert `clothes` and `eletronics` into **Rubles** at live world-market `sellRub` prices with a **+35% Western-to-East scarcity premium**, tracked in the F9 ledger.
- **Economy Ledger:** Credited USD remittances also appear under **Spending by western tourists** (`tourism_usd_ledger`).
- **Save-Safe Sidecar:** Moved `westpaket.bin` (v2) to `%LOCALAPPDATA%\GRML\mod_data\familyremittances\<SaveName>\westpaket.bin` so vanilla save folders and `.zip` archives are never modified.
- **Dual-Mode Support:** Added standalone **RML** and **TesmioLoader** support alongside **GRML**.

## 1.0.0
- Initial release of **Westpaket** (`FamilyRemittances.dll`) for GRML v2+.
- Implemented citizen Western-ties cohort registry, monthly remittance rollover, 3 border customs policy modes, `westpaket.bin` sidecar persistence, and `F9` ImGui controls & ledger.
