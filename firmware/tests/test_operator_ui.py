from pathlib import Path
src = Path("..", "report-manager", "field", "device.js").read_text()
assert '["Diagnostica e collaudo",[technicalPanel,networkPanel,archiveTestPanel,smbPanel]]' in src
assert 'technicalPanel.querySelector(".lab-files").append($("#test-settings"))' in src
assert 'authBar.append(keyLabel)' in src
assert 'fieldPill("backup","Non operativo","neutral")' in src
assert 'Solo PC e SD di prova: espulsione sicura Windows già completata? Non usare sul TL2310.' in src
assert 'consultazione TL2310 non validata' in src
assert 'field.owner!=="USB_HOST"||status.busy||!status.experimental_handoff||field.loading' in src
assert 'X-PoC-Host-Ejected' in src and 'X-Test-Admin' in src
assert '["Report e QC",[analytic,draftPanel]]' in src
assert 'field-technical-status' in src
print("PASS operator UI separation contract (static)")
