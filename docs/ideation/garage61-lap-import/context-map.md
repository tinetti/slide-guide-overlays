# Context Map: garage61-lap-import

**Phase**: 1 | **Gates**: 5/5 ready | **Verdict**: GO

## Risks from the scout
1. `std::from_chars` needs C++17; iron.vcxproj and telemetry-tests.vcxproj set no LanguageStandard (xr_layer does).
2. `parseYamlStr()` can throw on an empty value after a quoted one: guard `count <= 0`, as `yamlText()` does.
3. `TrackConfigName` may be the text `null` for tracks without a layout (unconfirmed).
4. Two laps in a renamed file can pass if the file ends before the second crossing: refuse driving on past the line.
5. A `LapDistPct` that rounds to 1.0f makes `add()` return false.
6. Compare the cell count with the header; accept a trailing newline.
7. `garage61SameName()`: byte-wise isalnum/tolower is wrong for UTF-8; normalize composed/decomposed forms.
8. Check "Use" in main.cpp before `lapImport.use()`; a false `save` callback means "couldn't be saved".
9. `disabled` must not follow the status text; update outside the rebuild branch; read `session` at the click.
10. `.row > :first-child { flex: 1 }` stretches the first of two buttons.
11. Smoke: CSV laps after the "only file" check; `Open-Picker` needs a parameter; dispose FakeSim in finally; InvariantCulture.
12. FakeSim session string must stay under 768 bytes.
13. Driver cut: 128 bytes at a character boundary, `lapWrite()` fails above it.
14. ` - ` in a driver or car name shifts the split: accepted, gives a warning.
15. Unverified until manual tests: channel signs, the session keys, the real file.
