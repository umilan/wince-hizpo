#!/usr/bin/env python3
"""Build the iPhone Shortcut "Car SD update": copies the newest release files from GitHub onto the car's SD card
in a card reader on the iPhone, without the Files app.

What it does when run:
  1. downloads release/SHA256SUMS from the repo's main branch (raw.githubusercontent.com)
  2. for every listed file except the PC zip: downloads it, checks its SHA-256 against the list and, if it matches,
     saves it on the card at the same path (GOCE.exe, CEProbe.exe, Apps/<app>/<exe>, Apps/Navigation/home.map),
     replacing the old one; a file whose hash does not match is not saved (an alert says which)
  3. shows a notification with the files it wrote
Home\\GOCE_prev.exe (the start guard's fallback) is never touched.

One-time setup on the iPhone: open the shortcut, in "Save File" tap the folder and choose the SD card's top level.
Output is unsigned; sign it on a Mac: shortcuts sign --mode anyone -i in.shortcut -o "Car SD update.shortcut"

usage: make_shortcut.py OUT.shortcut [BASE_URL]
"""
import plistlib, sys, uuid

BASE = sys.argv[2] if len(sys.argv) > 2 else "https://raw.githubusercontent.com/umilan/wince-hizpo/main/release/"
OBJ = "\ufffc"                                          # where a variable sits inside a text


def U():
    return str(uuid.uuid4()).upper()


def out(uid, name):                                     # a reference to an earlier action's output
    return {"OutputUUID": uid, "Type": "ActionOutput", "OutputName": name}


def var(name):
    return {"Type": "Variable", "VariableName": name}


def att(ref):                                           # a whole parameter that is one variable
    return {"Value": ref, "WFSerializationType": "WFTextTokenAttachment"}


def txt(*parts):                                        # text with variables: parts are str or refs
    s, at = "", {}
    for p in parts:
        if isinstance(p, str):
            s += p
        else:
            at["{%d, 1}" % len(s)] = p
            s += OBJ
    return {"Value": {"string": s, "attachmentsByRange": at}, "WFSerializationType": "WFTextTokenString"}


def act(ident, uid=None, **params):
    p = dict(params)
    if uid:
        p["UUID"] = uid
    return {"WFWorkflowActionIdentifier": "is.workflow.actions." + ident, "WFWorkflowActionParameters": p}


A = []
u_base, u_sums, u_lines = U(), U(), U()
A.append(act("comment", WFCommentActionText="Car SD update: copies the newest release files (github.com/umilan/wince-hizpo) "
             "onto the car's SD card. Setup once: in Save File below, tap the folder and choose the SD card's top level."))
A.append(act("gettext", u_base, WFTextActionText=BASE))
A.append(act("downloadurl", u_sums, WFURL=txt(out(u_base, "Text"), "SHA256SUMS"), WFHTTPMethod="GET"))
A.append(act("text.split", u_lines, text=att(out(u_sums, "Contents of URL")), WFTextSeparator="New Lines"))
g_rep = U()
A.append(act("repeat.each", U(), WFInput=att(out(u_lines, "Split Text")), GroupingIdentifier=g_rep, WFControlFlowMode=0))
u_parts, u_hash, u_path = U(), U(), U()
A.append(act("text.split", u_parts, text=att(var("Repeat Item")), WFTextSeparator="Custom", WFTextCustomSeparator="  "))
A.append(act("getitemfromlist", u_hash, WFInput=att(out(u_parts, "Split Text")), WFItemSpecifier="First Item"))
A.append(act("getitemfromlist", u_path, WFInput=att(out(u_parts, "Split Text")), WFItemSpecifier="Last Item"))
g_if1 = U()                                             # skip the PC zip and empty lines
A.append(act("conditional", U(), WFInput={"Type": "Variable", "Variable": att(out(u_path, "Item from List"))},
             WFCondition=999, WFConditionalActionString=".zip", GroupingIdentifier=g_if1, WFControlFlowMode=0))
g_if0 = U()
A.append(act("conditional", U(), WFInput={"Type": "Variable", "Variable": att(out(u_path, "Item from List"))},
             WFCondition=100, GroupingIdentifier=g_if0, WFControlFlowMode=0))
u_file, u_sha = U(), U()
A.append(act("downloadurl", u_file, WFURL=txt(out(u_base, "Text"), out(u_path, "Item from List")), WFHTTPMethod="GET"))
A.append(act("hash", u_sha, WFInput=att(out(u_file, "Contents of URL")), WFHashType="SHA256"))
g_if2 = U()
A.append(act("conditional", U(), WFInput={"Type": "Variable", "Variable": att(out(u_sha, "Hash"))},
             WFCondition=4, WFConditionalActionString=txt(out(u_hash, "Item from List")), GroupingIdentifier=g_if2, WFControlFlowMode=0))
A.append(act("documentpicker.save", U(), WFInput=att(out(u_file, "Contents of URL")), WFAskWhereToSave=False,
             WFSaveFileOverwrite=True, WFFileDestinationPath=txt(out(u_path, "Item from List"))))
A.append(act("appendvariable", U(), WFVariableName="Saved", WFInput=txt(out(u_path, "Item from List"))))
A.append(act("conditional", U(), GroupingIdentifier=g_if2, WFControlFlowMode=1))
A.append(act("alert", U(), WFAlertActionTitle="Not saved", WFAlertActionCancelButtonShown=False,
             WFAlertActionMessage=txt(out(u_path, "Item from List"), ": the download does not match its SHA-256 in the list "
                                      "(GitHub may still serve an older copy: try again in 5 minutes).")))
A.append(act("conditional", U(), GroupingIdentifier=g_if2, WFControlFlowMode=2))
A.append(act("conditional", U(), GroupingIdentifier=g_if0, WFControlFlowMode=2))
A.append(act("conditional", U(), GroupingIdentifier=g_if1, WFControlFlowMode=2))
A.append(act("repeat.each", U(), GroupingIdentifier=g_rep, WFControlFlowMode=2))
A.append(act("notification", U(), WFNotificationActionTitle="Car SD card updated",
             WFNotificationActionBody=txt(var("Saved"))))

wf = {
    "WFWorkflowMinimumClientVersion": 900, "WFWorkflowMinimumClientVersionString": "900",
    "WFWorkflowClientVersion": "2302.0.4",
    "WFWorkflowIcon": {"WFWorkflowIconStartColor": 4282601983, "WFWorkflowIconGlyphNumber": 59511},
    "WFWorkflowTypes": [], "WFWorkflowInputContentItemClasses": [], "WFWorkflowImportQuestions": [],
    "WFWorkflowOutputContentItemClasses": [], "WFWorkflowHasShortcutInputVariables": False,
    "WFQuickActionSurfaces": [], "WFWorkflowActions": A,
}
with open(sys.argv[1], "wb") as f:
    plistlib.dump(wf, f, fmt=plistlib.FMT_BINARY)
print(f"wrote {sys.argv[1]}: {len(A)} actions")
