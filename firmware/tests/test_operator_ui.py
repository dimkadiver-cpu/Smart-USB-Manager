from pathlib import Path
src = Path("..", "report-manager", "field", "device.js").read_text()
assert '["Sistema e diagnostica","cpu",[technicalPanel]]' in src
assert 'systemTests.querySelector("div").append(networkPanel,archiveTestPanel,smbPanel)' in src
assert 'systemOperations.append(otaMonitorReleaseHome)' in src
assert 'diagnosticsBody.append(firmwareTechnical)' in src
assert 'technicalOriginal.querySelector(".lab-files").append($("#test-settings"))' in src
assert 'authBar.append(keyLabel)' in src
assert 'fieldPill("backup","Non operativo","neutral")' in src
assert 'Solo PC e SD di prova: espulsione sicura Windows già completata? Non usare sul TL2310.' in src
assert 'completare il salvataggio delle misure' in src
assert 'field.owner!=="USB_HOST"||status.busy||!status.experimental_handoff||field.loading' in src
assert 'X-PoC-Host-Ejected' in src and 'X-Test-Admin' in src
assert '["Report Manager","table",[reportSettings]]' in src
assert 'reportSettings.append(analytic)' in src
assert 'draftPanel.hidden=![1,4,6].includes(index)' in src
assert 'settingsDialog.querySelector(".settings-form").append(draftPanel)' in src
assert '["Rete e connessione","wifi",[networkNotice]]' in src
assert '["Backup SMB","cloud",[backupSettings]]' in src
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

assert 'work.hidden=!consulting' in src
# Auto-read still invokes the real button exactly once per scope; the
# transient UI flag suppresses redundant toast feedback, not the read.
assert 'if(!field.auto[scope]&&!button.disabled){field.auto[scope]=true;automaticFieldRead=true;try{button.click();}finally{automaticFieldRead=false;}}' in src
assert 'const automatic=automaticFieldRead;' in src
assert 'fieldMsg("Lettura CSV…", "progress",automatic)' in src
assert 'fieldMsg("CSV caricati.", "success",automatic)' in src
assert 'field.owner!=="FIRMWARE"||field.status?.busy' in src
assert 'field-months' in src and 'originalDrawArchive()' in src
assert 'fieldNotices' in src and 'Backup di collaudo' in src
assert 'Le prove sperimentali sono riservate a PC e dati sintetici' in src
assert 'toolsBox.append(localImport' in src
print("PASS operator state/workspace and grouped archive contracts (static)")

assert '["Firmware","cpu",[firmwareSettings]]' in src
assert 'firmwareSettings.append(otaMonitorPanel,secureFirmwarePanel)' in src
assert 'field-ota-monitor' not in src
assert 'authBar.after(otaMonitorPanel)' not in src
assert 'category(firmwareCategory)' in src
