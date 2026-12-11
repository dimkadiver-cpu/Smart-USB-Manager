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

assert 'header.querySelector(".brandline").remove()' in src
assert 'compactHeader.append(modeAction,compactDevice)' in src
assert 'compactTop.append(header,nav)' in src
assert 'modeAction.hidden=field.owner!=="FIRMWARE"' in src
assert 'modeAction.hidden=true' in src
assert '$("#field-return").disabled=!ready||field.loading||!status.experimental_handoff' in src
mockup = Path("../docs/mockups/smart-usb-manager.html").read_text()
assert "<h3>Flusso operativo</h3>" not in mockup
assert '.compact-header .mode-action[hidden]{display:none!important}' in mockup
print("PASS compact header and preserved experimental return gate")
