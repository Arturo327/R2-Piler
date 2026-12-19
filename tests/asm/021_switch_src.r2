enum f108_Dias : i64 {
	Lunes = 1,
	Martes = 2,
	Viernes = 5,
	Sabado = 6,
	Domingo = 7,
}

var f108_g : i64 = 0;

fn f108_bump(x : i64) : i64 {
	f108_g = f108_g + 1;
	return x;
}

fn f108_day(d : f108_Dias) : i64 {
	switch (d) {
	case (f108_Dias.Viernes) {
		return 10;
	}
	case (f108_Dias.Sabado, f108_Dias.Domingo) {
		return 20;
	}
	default {
		return 30;
	}
	}
}

fn f108_classify(n : i64) : i64 {
	var r : i64 = 0;

	switch (n) {
	case (1, 2) {
		r = 100;
	}
	case (3) {
		var local : i64 = 7;
		r = local;
	}
	default {
		r = 1;
	}
	}
	return r;
}

pub fn f108_main() : i64 {
	if (f108_day(f108_Dias.Viernes) != 10) { return 1; }
	if (f108_day(f108_Dias.Sabado) != 20) { return 2; }
	if (f108_day(f108_Dias.Domingo) != 20) { return 3; }
	if (f108_day(f108_Dias.Lunes) != 30) { return 4; }

	if (f108_classify(1) != 100) { return 5; }
	if (f108_classify(2) != 100) { return 6; }
	if (f108_classify(3) != 7) { return 7; }
	if (f108_classify(9) != 1) { return 8; }

	f108_g = 0;
	var z : i64 = 0;

	switch (f108_bump(3)) {
	case (1, 2) { z = 1; }
	case (3) { z = 2; }
	default { z = 3; }
	}
	if (z != 2) { return 9; }
	if (f108_g != 1) { return 10; }

	var n8 : i8 = 2;

	switch (n8) {
	case (-1) { z = 40; }
	case (2) { z = 41; }
	default { z = 42; }
	}
	if (z != 41) { return 11; }

	switch (n8) {
	case (2 + 3) { z = 50; }
	default { z = 51; }
	}
	if (z != 51) { return 12; }

	var e : i64 = 0;

	switch (e) {
	case (0) { }
	default { return 13; }
	}
	return 0;
}

fn f110_classify(n : i64) : i64 {
	switch (n) {
	case (1)
		return 10;
	case (2) {
		return 20;
	}
	default
		return 30;
	}
}

pub fn f110_main() : i64 {
	if (f110_classify(1) != 10) { return 1; }
	if (f110_classify(2) != 20) { return 2; }
	if (f110_classify(3) != 30) { return 3; }

	var r : i64 = 0;
	var n : i64 = 2;

	switch (n) {
	case (1)
		r = 1;
	case (2)
		r = 2;
	case (3, 4) {
		var t : i64 = 5;
		r = t;
	}
	default
		r = 9;
	}
	if (r != 2) { return 4; }

	n = 3;

	switch (n) {
	case (1) r = 10;
	case (2) r = 30;
	default r = 40;
	}
	if (r != 40) { return 5; }

	switch (n) {
	case (3) if (r == 40) r = 70; else r = 71;
	default r = 0;
	}
	if (r != 70) { return 6; }

	switch (n) {
	case (4)
		r = 80;
	default
		if (r == 70) r = 90; else r = 91;
	}
	if (r != 90) { return 7; }

	return 0;
}

// Dense switch dispatch: 16 contiguous case values.
// A linear EQ/JNZ chain is O(n) per call; this fixture drives the
// jump-table lowering and checks that dispatch gets close to O(1).
fn f168_dense(n : i64) : i64 {
	switch (n) {
	case (0) { return 100; }
	case (1) { return 101; }
	case (2) { return 102; }
	case (3) { return 103; }
	case (4) { return 104; }
	case (5) { return 105; }
	case (6) { return 106; }
	case (7) { return 107; }
	case (8) { return 108; }
	case (9) { return 109; }
	case (10) { return 110; }
	case (11) { return 111; }
	case (12) { return 112; }
	case (13) { return 113; }
	case (14) { return 114; }
	case (15) { return 115; }
	default { return -1; }
	}
}

pub fn f168_main() : i64 {
	var i : i64 = 0;
	while (i < 1000) {
		var n : i64 = i & 15;
		if (f168_dense(n) != 100 + n) { return 1; }
		i = i + 1;
	}
	if (f168_dense(99) != -1) { return 2; }
	if (f168_dense(-7) != -1) { return 3; }
	return 0;
}

// Wide dense switch: 64 contiguous values. Exercises the jump-table
// lowering at a size where a linear EQ/JNZ chain is O(32) per call.
fn f169_wide(n : i64) : i64 {
	switch (n) {
	case (0) { return 1000; }
	case (1) { return 1001; }
	case (2) { return 1002; }
	case (3) { return 1003; }
	case (4) { return 1004; }
	case (5) { return 1005; }
	case (6) { return 1006; }
	case (7) { return 1007; }
	case (8) { return 1008; }
	case (9) { return 1009; }
	case (10) { return 1010; }
	case (11) { return 1011; }
	case (12) { return 1012; }
	case (13) { return 1013; }
	case (14) { return 1014; }
	case (15) { return 1015; }
	case (16) { return 1016; }
	case (17) { return 1017; }
	case (18) { return 1018; }
	case (19) { return 1019; }
	case (20) { return 1020; }
	case (21) { return 1021; }
	case (22) { return 1022; }
	case (23) { return 1023; }
	case (24) { return 1024; }
	case (25) { return 1025; }
	case (26) { return 1026; }
	case (27) { return 1027; }
	case (28) { return 1028; }
	case (29) { return 1029; }
	case (30) { return 1030; }
	case (31) { return 1031; }
	case (32) { return 1032; }
	case (33) { return 1033; }
	case (34) { return 1034; }
	case (35) { return 1035; }
	case (36) { return 1036; }
	case (37) { return 1037; }
	case (38) { return 1038; }
	case (39) { return 1039; }
	case (40) { return 1040; }
	case (41) { return 1041; }
	case (42) { return 1042; }
	case (43) { return 1043; }
	case (44) { return 1044; }
	case (45) { return 1045; }
	case (46) { return 1046; }
	case (47) { return 1047; }
	case (48) { return 1048; }
	case (49) { return 1049; }
	case (50) { return 1050; }
	case (51) { return 1051; }
	case (52) { return 1052; }
	case (53) { return 1053; }
	case (54) { return 1054; }
	case (55) { return 1055; }
	case (56) { return 1056; }
	case (57) { return 1057; }
	case (58) { return 1058; }
	case (59) { return 1059; }
	case (60) { return 1060; }
	case (61) { return 1061; }
	case (62) { return 1062; }
	case (63) { return 1063; }
	default { return -1; }
	}
}

pub fn f169_main() : i64 {
	var i : i64 = 0;
	while (i < 1000) {
		var n : i64 = i & 63;
		if (f169_wide(n) != 1000 + n) { return 1; }
		i = i + 1;
	}
	if (f169_wide(200) != -1) { return 2; }
	return 0;
}

// Sparse switch: 16 case values spaced 1000 apart. Too f170_sparse for a
// jump table, so this drives the balanced comparison-tree lowering.
fn f170_sparse(n : i64) : i64 {
	switch (n) {
	case (1000) { return 1; }
	case (2000) { return 2; }
	case (3000) { return 3; }
	case (4000) { return 4; }
	case (5000) { return 5; }
	case (6000) { return 6; }
	case (7000) { return 7; }
	case (8000) { return 8; }
	case (9000) { return 9; }
	case (10000) { return 10; }
	case (11000) { return 11; }
	case (12000) { return 12; }
	case (13000) { return 13; }
	case (14000) { return 14; }
	case (15000) { return 15; }
	case (16000) { return 16; }
	default { return -1; }
	}
}

pub fn f170_main() : i64 {
	var i : i64 = 0;
	while (i < 1000) {
		var k : i64 = i & 15;
		if (f170_sparse(1000 * (k + 1)) != k + 1) { return 1; }
		i = i + 1;
	}
	if (f170_sparse(7) != -1) { return 2; }
	if (f170_sparse(999999) != -1) { return 3; }
	return 0;
}

pub fn main() : i64 {
	if ((f108_main() & 255) != 0) { return 1; }
	if ((f110_main() & 255) != 0) { return 2; }
	if ((f168_main() & 255) != 0) { return 3; }
	if ((f169_main() & 255) != 0) { return 4; }
	if ((f170_main() & 255) != 0) { return 5; }
	return 0;
}
