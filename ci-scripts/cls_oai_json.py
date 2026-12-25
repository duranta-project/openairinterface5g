# SPDX-License-Identifier: LicenseRef-CSSL-1.0

#---------------------------------------------------------------------
# KPI report of a CI run: one JSON object per line (JSON Lines), each
# carrying the run/test context, for loading into a database
#---------------------------------------------------------------------

import json
import os
import subprocess

def UeKpis(ues, successes, kpis, args):
	# kpis: per UE, a dict {metric: (value, unit)}
	return [
		{'metric': metric, 'value': float(value), 'unit': unit, 'ue': ue.getName(), 'status': 'OK' if success else 'KO', 'args': args}
		for ue, success, ue_kpis in zip(ues, successes, kpis)
		for metric, (value, unit) in ue_kpis.items()
	]

def RTStatsKpis(datalog):
	# datalog as returned by Analysis.analyze_rt_stats()
	kpis = []
	for k, (avg, maxval, count, valnorm) in datalog['Data'].items():
		dev = datalog['DeviationThreshold'][k]
		ok = 1.0 - dev <= float(valnorm) <= 1.0 + dev
		kpis.append({'metric': f'rt.{k}', 'value': float(avg), 'unit': 'us', 'max': float(maxval), 'count': int(count),
			     'ref': datalog['Ref'][k], 'status': 'OK' if ok else 'KO'})
	return kpis

def WriteKpis(filename, g_ctx, kpis):
	run = {
		'job': os.environ.get('JOB_NAME', 'local'),
		'build_id': os.environ.get('BUILD_ID', ''),
		'build_url': os.environ.get('BUILD_URL', ''),
		'repository': g_ctx.repository,
		'branch': g_ctx.branch,
		'target_branch': g_ctx.targetBranch,
		'merge': g_ctx.merge,
		'commit': subprocess.check_output(['git', 'log', '-n1', '--pretty=format:%H'], text=True).strip(),
	}
	with open(filename, 'w') as f:
		for kpi in kpis:
			kpi.update(run)
			f.write(json.dumps(kpi) + '\n')
