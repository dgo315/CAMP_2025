#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

#define GEN_PUR_REGISTER_NUM 32
// #define MEMORY_BASE 0x0FFFF000 // 데이터 메모리 시작 주소
#define MEMORY_MAX  0x10000000


// 컴퓨터 내부 구성 요소 정의
uint8_t Memory[MEMORY_MAX];

typedef struct {
	uint32_t R[GEN_PUR_REGISTER_NUM];
	uint32_t PC;
	uint32_t IR;
} Processor;
Processor processor;

// Control signal 정의
typedef struct {
	int regDst; // rd를 쓰는 instruction이면 1, 아니면 0
	int jump; // jump instruction이면 1, 아니면 0
	int branch; // branch instruction이면 1, 아니면 0
	int memRead; // 메모리의 값을 읽어오는 instruction(lw)이면 1, 아니면 0
	int memWrite; // 메모리에 값을 쓰는 instruction(sw)이면 1, 아니면 0
	int mem2Reg; // 메모리에 있는 값을 레지스터로 Write Back하는 instruction이면 1, 아니면 0
	int aluOp; // ALU의 operation을 지정함
	int aluSrc; // ALU의 두번째 input 값으로 sign_ext_imm 값을 쓰면 1, 레지스터 값을 쓰면 0
	int regWrite; // 레지스터에 값을 쓰면 1, 아니면 0
} Control;
Control control;

typedef struct {
	unsigned int opcode;
	unsigned int rs, rt, rd;
	unsigned int shamt;
	unsigned int funct;
	unsigned int immediate;
	unsigned int address;
	int val_rs, val_rt;
	uint32_t mem_data;
} Instruction;
Instruction instr;

typedef struct {
	int w_reg;
	uint32_t w_data;
	
} WBBuffer;
WBBuffer wb;

// 최종 state 출력을 위한 cnt 변수
int cycle_cnt = 0;
int Rcnt = 0;
int Icnt = 0;
int Jcnt = 0;


// Single Cycle 동작 함수
void instructionFetch();
void decode(int instruction);
void execute(Instruction inst);
void loadOrStore(Instruction inst);
void writeBack();

// 기타 동작 함수
void input2Memory(FILE* file);
void init_reg();
void init_decoded_inst();
void resetWb();
void setControlSignals(uint32_t opcode, uint32_t funct);
void printState();



int main() {
	FILE* file = fopen("simple3.bin", "rb"); // file name 변경을 통해 program 실행 (simple2.c, simple3.c ....)
	if (!file) {
		printf("File opening failed\n");
		return 0;
	}
	printf("File open Successed.\n");

	input2Memory(file); // input instruction을 메모리에 적재
	fclose(file);

	init_reg();

	// data path , Single-Cycle steps
	while (processor.PC < 0xFFFFFFFF) {
		printf("\n[%dth Cycle]", cycle_cnt + 1);
		instructionFetch();
		decode(processor.IR);
		execute(instr);
		loadOrStore(instr);
		writeBack();

		init_decoded_inst();
		cycle_cnt++;
	}

	printState();
	
	return 0;
}


void input2Memory(FILE* file) {
	uint32_t addr = 0;
	uint8_t buffer[4];

	printf("\n< Memory >\n");
	while (fread(buffer, sizeof(uint8_t), 4, file) == 4) {
		if (addr + 3 >= MEMORY_MAX) break;
		Memory[addr + 3] = buffer[0];
		Memory[addr + 2] = buffer[1];
		Memory[addr + 1] = buffer[2];
		Memory[addr] = buffer[3];

		uint32_t inst = (buffer[0] << 24) |
			(buffer[1] << 16) |
			(buffer[2] << 8) |
			buffer[3];

		printf("[0x%08X] : 0x%08X\n", 0x00000000 + addr, inst);

		addr += 4;
	}
}

void init_reg() {
	for (int i = 0; i < 32; i++) {
		processor.R[i] = 0;
	}

	processor.R[29] = 0x10000000; // initial SP value : 0x1000:0000
	processor.R[31] = 0xFFFFFFFF; // initial LR value : 0xFFFF:FFFF

	processor.PC = 0; // initial PC value : 0x0000:0000 (Beginning point of program)
	processor.IR = 0; // initial IR value : 0x0000:0000 (NULL)

	printf("\n==== Register value initialize ====\n");
	printf("PC Register : 0x%08X\n", processor.PC);
	printf("SP Register : 0x%08X\n", processor.R[29]);
	printf("LR Register : 0x%08X\n", processor.R[31]);
	printf("===================================\n");
}

void resetWb() {
	wb.w_reg = 0; 
	wb.w_data = 0;
}

void init_decoded_inst() {
	instr = (Instruction){ 0 };
}

void setControlSignals(uint32_t opcode, uint32_t funct) {
	// Control signal에 저장된 데이터 초기화
	control = (Control){ 0 };

	// R-type
	if (opcode == 0x00) {
		control.regDst = 1;
		control.aluSrc = 0;
		control.mem2Reg = 0;
		control.regWrite = 1;
		control.aluOp = 2;

		if (funct == 0x08) {// jr
			control.jump = 1; 
			control.regWrite = 0;
		}
		else if (funct == 0x09) { // jalr
			control.jump = 1;
			control.regWrite = 1;
			control.regDst = 0;
		}
		else {
			control.regWrite = 1;
		}
	}

	// I-type, J-type
	else {
		switch (opcode) {
		case 0x23: // lw
			control.regDst = 0;
			control.aluSrc = 1;
			control.mem2Reg = 1;
			control.regWrite = 1;
			control.memRead = 1;
			break;
		case 0x2B: // sw
			control.aluSrc = 1;
			control.memWrite = 1;
			break;
		case 0x04: case 0x05: // beq, bne
			control.branch = 1;
			control.aluOp = 1;
			break;
		case 0x08: case 0x09: case 0x0C: case 0x0D: case 0x0A: // addi, addiu, andi, ori, slti
			control.regDst = 0;
			control.aluSrc = 1;
			control.mem2Reg = 0;
			control.regWrite = 1;
			control.aluOp = 0;
			break;
		case 0x02: case 0x03: // j, jal
			control.jump = 1;
			if (opcode == 0x03) control.regWrite = 1;
			break;
		}
	}

	/*
	printf("[Control] regWrite: %d, regDst: %d, memRead: %d, memWrite: %d, aluSrc: %d, branch: %d, jump: %d\n",
		control.regWrite, control.regDst, control.memRead, control.memWrite,
		control.aluSrc, control.branch, control.jump);
	*/
}

void printState() {
	printf("\n\n=========== Application Execution Information ===========\n");
	printf("Total of Cycle : %d\n", cycle_cnt);
	printf("PC  = 0x%08X\n", processor.PC);
	printf("Total of R-type Instruction : %d\n", Rcnt);
	printf("Total of I-type Instruction : %d\n", Icnt);
	printf("Total of J-type Instruction : %d\n", Jcnt);
	printf("Result value : 0x%08X (%d)\n", processor.R[2], processor.R[2]);
	printf("=========================================================");
}


// SIngle-Cycle 함수 구현 시작

// IF (Instruction Fetch)
void instructionFetch() {
	if (processor.PC + 3 >= MEMORY_MAX) return 0;

	// Instruction Register에 비트 저장
	processor.IR = (Memory[processor.PC + 3] << 24) | 
		(Memory[processor.PC + 2] << 16) |
		(Memory[processor.PC + 1] << 8) |
		(Memory[processor.PC]);
	// 8비트(1바이트)씩 나눠 메모리에 저장되어 있는 명령어 IR에 fetch

	// pc 값 update
	processor.PC += 4;

	if (processor.IR == 0xFFFFFFFF) { // 종료 명령어 감지
		printState();
		exit(0);
	}

	//printf("\tPC: 0x%08X\n\t\tInst : 0x%08X = ", processor.PC - 4, processor.IR);
}

// ID (Instruction Decode) / RF (Register operand Fetch)
// inst를 RegFile로 하는게 더 나으려나
void decode(int inst) {
	// 매개변수 inst = IR
	// IR에서 명령어 decode한 후 instr에 데이터 저장
	
	// opcode 추출
	instr.opcode = (inst >> 26) & 0x3F;

	// R-type
	if (instr.opcode == 0x00) { 
		instr.rs = (inst >> 21) & 0x1F;
		instr.rt = (inst >> 16) & 0x1F;
		instr.rd = (inst >> 11) & 0x1F;
		instr.shamt = (inst >> 6) & 0x1F;
		instr.funct = inst & 0x3F;
		Rcnt++;
	}

	// J-type
	else if (instr.opcode == 0x02 || instr.opcode == 0x03) { 
		instr.address = inst & 0x03FFFFFF;
		Jcnt++;
	}

	// I-type
	else { 
		instr.rs = (inst >> 21) & 0x1F;
		instr.rt = (inst >> 16) & 0x1F;
		instr.immediate = inst & 0xFFFF;
		if (instr.immediate & 0x8000) instr.immediate |= 0xFFFF0000;
		Icnt++;
	}

	instr.val_rs = processor.R[instr.rs];
	instr.val_rt = processor.R[instr.rt];

	setControlSignals(instr.opcode, instr.funct);
}

// EX (Execute)
void execute(Instruction inst) {
	uint32_t alu_input2;
	uint32_t result = 0;

	// 1. J-type 연산
	if (instr.opcode == 0x03) { // jal
		uint32_t target = (processor.PC & 0xF0000000) | (instr.address << 2);
		wb.w_reg = 31;
		wb.w_data = processor.PC; // return address 저장
		processor.PC = target;

		printf("\tjal : PC <- 0x%08X and R[31] <- 0x%08X\n", target, wb.w_data);
		return;
	}
	else if (instr.opcode == 0x00 && instr.funct == 0x08) { // jr
		processor.PC = instr.val_rs;
		printf("\tjr : PC <- 0x%08X\n", processor.PC);
		return;
	}
	else if (instr.opcode == 0x02) { // j
		uint32_t target = (processor.PC & 0xF0000000) | (instr.address << 2);
		processor.PC = target;

		printf("\tj : PC <- 0x%08X\n", target);
		return;
	}
	else if (instr.opcode == 0x00 && instr.funct == 0x09) { // jalr
		wb.w_reg = 31;
		wb.w_data = processor.PC;
		processor.PC = instr.val_rs;

		printf("\tjalr : PC <- 0x%08X and R[31] <- 0x%08X\n", processor.PC, wb.w_data);
		return;
	}

	// 2. R-type 연산
	else if (instr.opcode == 0x00) {
		alu_input2 = instr.val_rt;

		if (instr.funct == 0x20) {
			result = instr.val_rs + alu_input2; // add
			printf("\tadd : R[%d] <- %d\n", instr.rd, result);
		}
		else if (instr.funct == 0x21) {
			result = instr.val_rs + alu_input2; // addu
			printf("\taddu : R[%d] <- %d\n", instr.rd, result);
		}
		else if (instr.funct == 0x22) {
			result = instr.val_rs - alu_input2; // sub
			printf("\tsub : R[%d] <- %d\n", instr.rd, result);
		}
		else if (instr.funct == 0x23) {
			result = instr.val_rs - alu_input2; // subu
			printf("\tsubu : R[%d] <- %d\n", instr.rd, result);
		}
		else if (instr.funct == 0x24) {
			result = instr.val_rs & alu_input2; // and
			printf("\tand : R[%d] <- %d\n", instr.rd, result);
		}
		else if (instr.funct == 0x25) {
			result = instr.val_rs | alu_input2; // or
			printf("\tor : R[%d] <- %d\n", instr.rd, result);
		}
		else if (instr.funct == 0x2A) {
			result = (instr.val_rs < alu_input2) ? 1 : 0; // slt
			printf("\tslt : R[%d] <- %d\n", instr.rd, result);
		}
		else if (instr.funct == 0x00 && instr.rs == 0 && instr.rt == 0 && instr.rd == 0 && instr.shamt == 0) {
			printf("\tnop\n");
			return;
		}
		else {
			printf("\tInvalid instruction : Not Operating\n");
			return;
		}
	}

	// 3. I-type 연산
	else {
		alu_input2 = instr.immediate;

		if (instr.opcode == 0x08) {
			result = instr.val_rs + alu_input2; // addi
			printf("\taddi : R[%d] <- %d\n", instr.rt, result);
		}
		else if (instr.opcode == 0x09) { 
			result = instr.val_rs + alu_input2; // addiu
			printf("\taddiu : R[%d] <- %d\n", instr.rt, result);
		}
		else if (instr.opcode == 0x0C) { // andi
			result = instr.val_rs & (instr.immediate & 0xFFFF); 
			printf("\tandi : R[%d] <- %d\n", instr.rt, result);
		}
		else if (instr.opcode == 0x0D) { // ori
			result = instr.val_rs | (instr.immediate & 0xFFFF); 
			printf("\tori : R[%d] <- %d\n", instr.rt, result);
		}
		else if (instr.opcode == 0x0A) { // slti
			result = (instr.val_rs < instr.immediate) ? 1 : 0; 
			printf("\tslti : R[%d] <- %d\n", instr.rt, result);
		}
		else if (instr.opcode == 0x0F) { // lui
			result = instr.immediate << 16;
			printf("\tlui : R[%d] <- 0x%08X\n", instr.rt, result);
		}

		else if (instr.opcode == 0x04) { // beq
			if (instr.val_rs == instr.val_rt) {
				processor.PC += (instr.immediate << 2);
				printf("\tbeq taken : PC <- 0x%08X\n", processor.PC);
				return;
			}
		}
		else if (instr.opcode == 0x05) { // bne
			if (instr.val_rs != instr.val_rt) {
				processor.PC += (instr.immediate << 2);
				printf("\tbne taken : PC <- 0x%08X\n", processor.PC);
				return;
			}
		}
		else if (instr.opcode == 0x23) { // lw
			result = instr.val_rs + alu_input2;
			printf("\tlw : Address <- R[%d](%d) + %d = 0x%08X\n",
				instr.rs, instr.val_rs, instr.immediate, result);
		}
		else if (instr.opcode == 0x2B) { // sw
			result = instr.val_rs + alu_input2;
			printf("\tsw : Address <- R[%d](%d) + %d = 0x%08X\n",
				instr.rs, instr.val_rs, instr.immediate, result);
		}

		else {
			printf("\tInvalid instruction: Not Operating\n");
			return;
		}
	}
	

	// 레지스터 쓰기일 때 wb 버퍼로 연산 값 넘기기
	if (control.regWrite) {
		wb.w_reg = control.regDst ? instr.rd : instr.rt;
		wb.w_data = result;
	}

	instr = inst;
}


// MEM (Memory Access)
void loadOrStore(Instruction inst) {
	if (inst.opcode == 0x23 || inst.opcode == 0x2B) {
		uint32_t addr = inst.val_rs + inst.immediate;

		if (addr + 3 >= MEMORY_MAX) return;

		if (inst.opcode == 0x23) {
			wb.w_reg = inst.rt;
			wb.w_data = (Memory[addr + 3] << 24) |
				(Memory[addr + 2] << 16) |
				(Memory[addr + 1] << 8) |
				Memory[addr];

			printf("\t\t[LW] R[%d] <- Memory[0x%08X] (0x%08X)\n",
				wb.w_reg, addr, wb.w_data);
		}
		else if (inst.opcode == 0x2B) {
			instr.mem_data = processor.R[inst.rt];

			Memory[addr + 3] = (instr.mem_data >> 24) & 0xFF;
			Memory[addr + 2] = (instr.mem_data >> 16) & 0xFF;
			Memory[addr + 1] = (instr.mem_data >> 8) & 0xFF;
			Memory[addr] = instr.mem_data & 0xFF;

			printf("\t\t[SW] Memory[0x%08X] <- R[%d] (0x%08X)\n",
				addr, inst.rt, instr.mem_data);
		}
	}
	else return;
}


// WB (Register Write Back result)
void writeBack() {
	if (control.regWrite && wb.w_reg != 0) {
		uint32_t old_val = processor.R[wb.w_reg];
		processor.R[wb.w_reg] = wb.w_data;
		printf("\t\t[WB] R[%d] <- 0x%08X\n", wb.w_reg, wb.w_data);
	}

	resetWb();
}