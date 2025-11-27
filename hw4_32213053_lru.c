#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

#define GEN_PUR_REGISTER_NUM 32
#define MEMORY_MAX 0x10000000

#define CACHE_SET_SIZE 64
#define CACHE_ASSO 4 // 4-way set associative cache
#define CACHE_LINE_SIZE 64

#define MAX_TAG_HISTORY 16384
int tag_history[CACHE_SET_SIZE][MAX_TAG_HISTORY] = { 0 };
int tag_count[CACHE_SET_SIZE] = { 0 };

// 컴퓨터 내부 구성 요소 정의
uint8_t Memory[MEMORY_MAX];


// Cache 구조체 정의
typedef struct {
	uint32_t tag;
	uint8_t data[CACHE_LINE_SIZE];
	int valid;
	int dirty; 
	int lru;
} CacheLine;

// tag : CacheLine의 상위 비트 (주소의 일부로 사용됨)
// data : CacheLine에 저장된 데이터 (한번 접근 시 64바이트가 한번에 저장됨)
// valid : CacheLine이 유효한지 여부 (1: 유효, 0: 무효)
// dirty : CacheLine이 메모리에 쓰여졌는지 여부 (1: dirty, 0: clean)
// lru : LRU 알고리즘을 위한 사용 여부

typedef struct {
	CacheLine lines[CACHE_ASSO];
} CacheSet;

typedef struct {
	CacheSet sets[CACHE_SET_SIZE];
} Cache;

Cache cache;



// processor 및 구성 요소 정의
typedef struct {
	uint32_t R[GEN_PUR_REGISTER_NUM];
	uint32_t PC;
	uint32_t IR;
} Processor;
Processor processor;

// Control signal 정의
typedef struct {
	int regDst;
	int regWrite;

	int aluCtrl;
	int aluOp;
	int aluSrc;

	int memRead;
	int memWrite;
	int memToReg;

	int jump;
	int branch;
} Control;
Control control;

// latch 구조체 정의
typedef struct {
	uint32_t pc_next;
	uint32_t inst_mem;
} if_id_latch;

typedef struct {
	uint32_t pc_next;
	uint32_t rs;
	uint32_t rt;
	uint32_t write_reg;
	uint32_t sign_ext_imm;
	uint32_t shamt;
	uint32_t funct;

	uint32_t read_data1;
	uint32_t read_data2;

	Control* ctrl;
	uint32_t inst_mem;  //  NOP 체크를 위한 필드

	//int invalid;
} id_ex_latch;

typedef struct {
	uint32_t alu_result;
	uint32_t rt_value;
	int rd;

	Control* ctrl;

	//int invalid;
} ex_mem_latch;

typedef struct {
	uint32_t mem_data;
	uint32_t alu_result;
	uint32_t write_reg;

	Control* ctrl;

	//int invalid;
} mem_wb_latch;



typedef struct {
	if_id_latch input; // ID의 input
	if_id_latch output; // ID의 output
} IF_ID;
IF_ID if_id;

typedef struct {
	id_ex_latch input; // EX의 input
	id_ex_latch output; // EX의 output
} ID_EX;
ID_EX id_ex;

typedef struct {
	ex_mem_latch input; // MEM의 input
	ex_mem_latch output; // MEM의 output
} EX_MEM;
EX_MEM ex_mem;

typedef struct {
	mem_wb_latch input; // WB의 input
	mem_wb_latch output; // WB의 output
} MEM_WB;
MEM_WB mem_wb;



// forwarding of data hazard 감지를 위한 구조체 정의 (stall은 따로 구현했음)
typedef struct {
	int forward_rs; // 0: no hazard, 1: forward from EX/MEM, 2: forward from MEM/WB
	int forward_rt; // 0: no hazard, 1: forward from EX/MEM, 2: forward from MEM/WB
} forwardingInfo;


// 최종 architectural state 출력을 위한 cnt 변수
int fetched_inst_cnt = 0;
int stall_inst_cnt = 0;
int cycle_cnt = 0;
int R_cnt = 0;
int I_cnt = 0;
int J_cnt = 0;
int sw_cnt = 0;
int lw_cnt = 0;
int branch_cnt = 0;
int nop_cnt = 0;
int wb_cnt = 0;
uint32_t pc_seq = 0;

// cache 관련 cnt 변수
int cache_hit_cnt = 0;
int cache_miss_cnt = 0;
int cold_miss_cnt = 0;
int conflict_miss_cnt = 0;




int halted = 0;
int stall = 0; // stall 여부 체크


// Single Cycle 동작 함수
void IF();
void ID();
void EX();
void MEM();
void WB();

// 기타 동작 함수
void input2Memory(FILE* file);
void init_reg();
void init_ctrl();
void init_latch();
Control* setControlSignals(uint32_t opcode, uint32_t funct);
void updateLatches();
void printState();
void print_inst();


forwardingInfo detectForwarding(id_ex_latch id_ex, ex_mem_latch ex_mem, mem_wb_latch mem_wb);
int detectStall(id_ex_latch id_ex_next, ex_mem_latch ex_mem);
int predictBranchTaken(uint32_t inst);
void flush_if_id_and_id_ex();

// 캐시 관련 함수 새롭게 정의
void init_cache();
uint32_t get_block_base(uint32_t addr);
uint32_t cache_read(uint32_t addr);
void cache_write(uint32_t addr, uint32_t data);
uint32_t get_tag(uint32_t addr);
uint32_t get_index(uint32_t addr);
uint32_t get_offset(uint32_t addr);
int select_lru_line(uint32_t index);
void update_lru(uint32_t index, int way);
void update_miss_type(uint32_t tag, uint32_t index);


int main() {
	FILE* file = fopen("simple4.bin", "rb"); // file name 변경을 통해 program 실행 (simple2.c, simple3.c ....)
	if (!file) {
		printf("File opening failed\n");
		return 0;
	}
	printf("File open Successed.\n");

	input2Memory(file); // input instruction을 메모리에 적재
	fclose(file);

	// 레지스터, 제어신호, 래치 초기화
	init_reg();
	init_ctrl();
	init_latch();
	init_cache();

	// data path , Pipelining steps
	while (!halted) {
		//printf("[CYCLE %d]\n", cycle_cnt + 1);
		// 하나의 사이클동안 모든 stage가 동시에 하나씩 실행됨
		// IF는 명령어 fetch, ID는 그 전 사이클에 fetch된 명령어 해석, EX는 그 전 decode된 명령어 수행...
		WB(); // mem_wb.current → processor.R[] 에 반영
		MEM(); // ex_mem.current → mem_wb.next에 저장
		EX(); // id_ex.current → ex_mem.next에 저장
		ID(); // if_id.current → id_ex.next에 저장
		IF(); // processor.PC → if_id.next에 저장

		//printf("\n\n");

		updateLatches(); // 모든 next → current로 복사 (사이클 + 1)
		cycle_cnt++;
		if (processor.PC == 0xFFFFFFFF
			&& if_id.input.inst_mem == 0
			&& id_ex.input.inst_mem == 0
			&& ex_mem.input.rd == -1
			&& mem_wb.input.write_reg == 0) {
			halted = 1;
		}
	}

	printState();

	return 0;
}

// 입력 명령어를 메모리에 적재하는 함수
// little endain (메모리 적재 방식)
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

// initializing functions
void init_reg() {
	for (int i = 0; i < 32; i++) {
		processor.R[i] = 0;
	}

	processor.R[29] = 0x01000000; // initial SP value : 0x1000:0000
	processor.R[31] = 0xFFFFFFFF; // initial LR value : 0xFFFF:FFFF

	processor.PC = 0x00000000; // initial PC value : 0x0000:0000 (Beginning point of program)
	processor.IR = 0x00000000; // initial IR value : 0x0000:0000 (NULL)

	printf("\n==== Register value initialize ====\n");
	printf("PC Register : 0x%08X\n", processor.PC);
	printf("SP Register : 0x%08X\n", processor.R[29]);
	printf("LR Register : 0x%08X\n", processor.R[31]);
	printf("===================================\n\n");
}

void init_ctrl() {
	control.regDst = 0;
	control.regWrite = 0;

	control.aluCtrl = 0;
	control.aluOp = 0;
	control.aluSrc = 0;

	control.memRead = 0;
	control.memWrite = 0;
	control.memToReg = 0;

	control.jump = 0;
	control.branch = 0;

	printf("\n==== Control signal initialize ====\n");
}

void init_latch() {
	memset(&if_id, 0, sizeof(IF_ID));
	memset(&id_ex, 0, sizeof(ID_EX));
	memset(&ex_mem, 0, sizeof(EX_MEM));
	memset(&mem_wb, 0, sizeof(MEM_WB));

	printf("\n==== Latch initialize ====\n");
}

void init_cache() {
	for (int i = 0; i < CACHE_SET_SIZE; i++) {
		for (int j = 0; j < CACHE_ASSO; j++) {
			cache.sets[i].lines[j].valid = 0;
			cache.sets[i].lines[j].dirty = 0;
			cache.sets[i].lines[j].lru = 0;
			cache.sets[i].lines[j].tag = 0;
			memset(cache.sets[i].lines[j].data, 0, CACHE_LINE_SIZE);
		}
	}

	printf("\n==== Cache initialize ====\n");
}

Control* setControlSignals(uint32_t opcode, uint32_t funct) {
	Control* ctrl = (Control*)malloc(sizeof(Control));

	// 모든 필드 초기화 
	ctrl->regDst = 0;
	ctrl->aluSrc = 0;
	ctrl->memToReg = 0;
	ctrl->regWrite = 0;
	ctrl->memRead = 0;
	ctrl->memWrite = 0;
	ctrl->branch = 0;
	ctrl->jump = 0;
	ctrl->aluOp = 0;

	if (opcode == 0x00) {  // R-type
		ctrl->regDst = 1;
		ctrl->regWrite = 1;
		ctrl->aluOp = 2;

		if (funct == 0x08) { // jr
			ctrl->jump = 1;
			ctrl->regWrite = 0;
		}
		else if (funct == 0x09) { // jalr
			ctrl->jump = 1;
			ctrl->regDst = 0;  // R[31] ← return address
			ctrl->regWrite = 1;
		}
		else if (funct == 0x00) { // sll
			ctrl->aluOp = 0; // shift 연산은 ALUOp 0으로 처리
			ctrl->aluSrc = 0;
		}
		else if (funct == 0x02 || funct == 0x03) { // srl, sra
			ctrl->aluOp = 0; // shift 연산은 ALUOp 0으로 처리
			ctrl->aluSrc = 0;
		}
		else if (funct == 0x26) { // xor
			ctrl->aluOp = 0; // xor 연산은 ALUOp 0으로 처리
		}
	}
	else {
		switch (opcode) {
		case 0x23: // lw
			ctrl->regDst = 0;
			ctrl->aluSrc = 1;
			ctrl->memToReg = 1;
			ctrl->regWrite = 1;
			ctrl->memRead = 1;
			ctrl->aluOp = 0;
			break;

		case 0x2B: // sw
			ctrl->aluSrc = 1;     // offset 사용
			ctrl->memWrite = 1;
			ctrl->regWrite = 0;
			ctrl->memToReg = 0;
			ctrl->regDst = 0;
			break;

		case 0x04: case 0x05: // beq, bne
			ctrl->branch = 1;
			ctrl->aluOp = 1;
			break;

		case 0x08: case 0x09: case 0x0C: case 0x0D: case 0x0A: case 0x0F: // addi, addiu, andi, ori, slti
			ctrl->regDst = 0;
			ctrl->aluSrc = 1;
			ctrl->memToReg = 0;
			ctrl->regWrite = 1;
			ctrl->aluOp = 0;
			break;

		case 0x02: case 0x03: // j, jal
			ctrl->jump = 1;
			if (opcode == 0x03) {
				ctrl->regWrite = 1; // jal → R[31] = PC+4
			}
			break;
		}
	}

	return ctrl;
}



void updateLatches() {
	// IF/ID 전파 (IF 단계가 가져온 명령어 유지)
	if_id.input = if_id.output;

	// ID/EX 전파 (stall 여부와 관계없이 항상 반영)
	id_ex.input = id_ex.output;

	// EX/MEM 및 MEM/WB 전파
	ex_mem.input = ex_mem.output;
	mem_wb.input = mem_wb.output;

	// 다음 사이클 준비: if_id의 output latch 초기화
	memset(&if_id.output, 0, sizeof(if_id.output));

	// 프로그램 카운터 보정 (stall된 명령어를 다시 fetch하기 위해)
	if (stall) {
		processor.PC -= 4;
		stall = 0;
	}
}


// forwarding 감지 함수
forwardingInfo detectForwarding(id_ex_latch id_ex, ex_mem_latch ex_mem, mem_wb_latch mem_wb) {
	forwardingInfo f = { 0, 0 };

	uint32_t rs = id_ex.rs;
	uint32_t rt = id_ex.rt;

	// Forwarding for rs
	if (ex_mem.ctrl && ex_mem.ctrl->regWrite && ex_mem.rd != 0 && ex_mem.rd == id_ex.rs) {
		f.forward_rs = 1;
	}
	else if (mem_wb.ctrl && mem_wb.ctrl->regWrite && mem_wb.write_reg != 0 && mem_wb.write_reg == id_ex.rs) {
		f.forward_rs = 2;
	}

	// Forwarding for rt
	if (ex_mem.ctrl && ex_mem.ctrl->regWrite && ex_mem.rd != 0 && ex_mem.rd == rt) {
		f.forward_rt = 1;
	}
	else if (mem_wb.ctrl && mem_wb.ctrl->regWrite && mem_wb.write_reg != 0 && mem_wb.write_reg == rt) {
		f.forward_rt = 2;
	}

	return f;
}


// branch prediction (Backward Taken, Forward Not taken) 함수
int predictBranchTaken(uint32_t inst) {
	uint32_t opcode = (inst >> 26) & 0x3F;
	int16_t offset = (int16_t)(inst & 0xFFFF);

	// offset이 0 또는 양수라면 = forward branch
	// offset이 음수라면 = backward branch
	// opcode가 beq 또는 bne이고 offset이 음수인 경우 -> backward branch일 때 taken으로 처리(1 반환)
	return (opcode == 0x04 || opcode == 0x05) && (offset < 0);
}

// flush 유틸리티 함수
void flush_if_id_and_id_ex() {
	memset(&if_id.input, 0, sizeof(if_id.input));
	memset(&if_id.output, 0, sizeof(if_id.output));

	memset(&id_ex.input, 0, sizeof(id_ex.input));
	memset(&id_ex.output, 0, sizeof(id_ex.output));
}



uint32_t get_block_base(uint32_t addr) {
	return addr & ~(CACHE_LINE_SIZE - 1);
}


uint32_t get_tag(uint32_t addr) {
	return addr >> 12; // tag 비트는 12 ~ 31 비트
}
uint32_t get_index(uint32_t addr) {
	return (addr >> 6) & (CACHE_SET_SIZE - 1); // index 비트는 6 ~ 11 비트
}
uint32_t get_offset(uint32_t addr) {
	return addr & (CACHE_LINE_SIZE - 1); // offset 비트는 0 ~ 5 비트
}



int select_lru_line(uint32_t index) {
	int lru_max = -1;
	int victim = 0;

	for (int i = 0; i < CACHE_ASSO; i++) {
		if (!cache.sets[index].lines[i].valid) {
			return i; // 유효하지 않은 라인이 있다면 해당 라인 선택
		}
		if(cache.sets[index].lines[i].lru > lru_max) {
			lru_max = cache.sets[index].lines[i].lru;
			victim = i; // 가장 오래된 라인 선택
		}
	}
	return victim; // 모든 라인이 유효하다면 가장 오래된 라인 선택
}


void update_lru(uint32_t index, int used_line) {
	for (int i = 0; i < CACHE_ASSO; i++) {
		if (i == used_line) {
			cache.sets[index].lines[i].lru = 0; // 가장 최근에 사용된 라인은 LRU 값 0으로 설정
		}
		else if (cache.sets[index].lines[i].valid) {
			cache.sets[index].lines[i].lru++; // 나머지 라인은 LRU 값 증가
		}
	}
}


void upadate_miss_type(uint32_t tag, uint32_t index) {
	int seen = 0; // 해당 캐시라인이 이미 본 적 있는지 여부

	for (int i = 0; i < tag_count[index]; i++) {
		if (tag_history[index][i] == tag) {
			seen = 1;
			break;
		}
	}

	if (seen) {
		conflict_miss_cnt++; // 이미 본 적 있는 태그라면 conflict miss
	}
	else {
		cold_miss_cnt++; // 처음 보는 태그라면 cold miss
		if (tag_count[index] < MAX_TAG_HISTORY) {
			tag_history[index][tag_count[index]++] = tag; // 태그 기록에 추가
		}
	}
}



uint32_t cache_read(uint32_t addr) {
	uint32_t tag = get_tag(addr);
	uint32_t index = get_index(addr);
	uint32_t offset = get_offset(addr);


	// 1. 캐시 탐색
	for (int i = 0; i < CACHE_ASSO; i++) {
		CacheLine* line = &cache.sets[index].lines[i];
		if(line->valid && line->tag == tag) {
			
			// 1-1. Cache Hit
			cache_hit_cnt++;
			cycle_cnt += 1; // Cache Hit 발생 시 캐시를 통한 빠른 접근으로 1 클록 사이클이 소요됨
			update_lru(index, i); // LRU 업데이트
			return *(uint32_t*)(line->data + offset); // 해당 데이터 반환
		}
	}

	// 2. Cache Miss
	cache_miss_cnt++;
	cycle_cnt += 1000; // Cache Miss 발생 시 메모리를 통한 직접 접근으로 1000 클록 사이클이 소요됨

	// cold_miss와 conflict_miss 구분
	upadate_miss_type(tag, index);
	
	int replace_way = select_lru_line(index); // LRU 알고리즘에 따라 교체할 라인 선택
	CacheLine* victim_line = &cache.sets[index].lines[replace_way]; // victim_line : 교체할 캐시 라인

	// 2-1. dirty 라인인 경우 메모리에 write-back
	if(victim_line->dirty && victim_line->valid) {
		uint32_t old_addr = (victim_line->tag << 12) | (index << 6);
		memcpy(&Memory[old_addr], victim_line->data, CACHE_LINE_SIZE);
	}

	// 2-2. victim_line에 새로운 데이터 블록을 로드
	uint32_t block_base = get_block_base(addr);
	memcpy(victim_line->data, &Memory[block_base], CACHE_LINE_SIZE); // 계산한 시작 블록 주소에서 캐시라인 크기(64B)만큼 캐시라인에 불러오기
	

	// 3. 새로운 캐시 라인 설정
	victim_line->tag = tag; // 새로운 tag 비트 설정
	victim_line->valid = 1; // valid 비트 설정
	victim_line->dirty = 0; // dirty 비트 초기화
	update_lru(index, replace_way); // 해당 캐시라인이 가장 최근에 사용되었다고 lru 비트 업데이트


	// 4. MEM 함수에서 WB단계로 넘겨줄 데이터 설정
	uint32_t data = 0;
	memcpy(&data, &victim_line->data[offset], sizeof(uint32_t));
	return data; // 해당 offset 위치의 데이터 반환
}


void cache_write(uint32_t addr, uint32_t data) {
	uint32_t tag = get_tag(addr);
	uint32_t index = get_index(addr);
	uint32_t offset = get_offset(addr);

	// 1. 캐시 탐색
	for (int i = 0; i < CACHE_ASSO; i++) {
		CacheLine* line = &cache.sets[index].lines[i];
		if(line->valid && line->tag == tag) {
			// 1-1. Cache Hit
			cache_hit_cnt++;
			cycle_cnt += 1; // Cache Hit 발생 시 캐시를 통한 빠른 접근으로 1 클록 사이클이 소요됨

			// Write-back 정책: 캐시에만 쓰고 dirty bit 설정
			memcpy(line->data + offset, &data, sizeof(uint32_t));
			line->dirty = 1; // dirty 비트 설정
			update_lru(index, i); // LRU 업데이트
			return;
		}
	}


	// 2. Cache Miss : Write back policy에 따라 캐시 미스 처리
	cache_miss_cnt++; // Cache Miss 발생
	cycle_cnt += 1000; // Cache Miss 발생 시 메모리를 통한 직접 접근으로 1000 클록 사이클이 소요됨

	// cold_miss와 conflict_miss 구분
	upadate_miss_type(tag, index);
	
	// Write allocation policy: cache miss 시 블록을 캐시로 가져온 후 쓰기 수행
	int replace_way = select_lru_line(index);
	CacheLine* victim_line = &cache.sets[index].lines[replace_way]; // victim_line : 교체할 캐시 라인

	// 2-1. victim_line이 dirty인 경우 메모리에 write-back
	if(victim_line->dirty && victim_line->valid) {
		uint32_t old_addr = (victim_line->tag << 12) | (index << 6);
		memcpy(&Memory[old_addr], victim_line->data, CACHE_LINE_SIZE);
	}

	// 2-2. victim_line에 새로운 데이터 블록을 cache로 로드
	uint32_t block_base = get_block_base(addr);
	memcpy(victim_line->data, &Memory[block_base], CACHE_LINE_SIZE); // 계산한 시작 블록 주소에서 캐시라인 크기(64B)만큼 캐시라인에 불러오기

	// 2-3. 새로운 data를 캐시 라인에 write
	memcpy(victim_line->data + offset, &data, sizeof(uint32_t)); // 해당 offset 위치에 데이터 쓰기

	// 2-4. 새로운 캐시 라인 설정
	victim_line->tag = tag; // 새로운 tag 비트 설정
	victim_line->valid = 1; // valid 비트 설정
	victim_line->dirty = 1; // dirty 비트 설정 (쓰기 했으므로)
	update_lru(index, replace_way); // 해당 캐시라인이 가장 최근에 사용되었다고 lru 비트 업데이트
}



// Pipeline stage functions ================================================
void IF() {
	if (processor.PC > MEMORY_MAX - 4) {
		//printf("[IF] [HALT] PC=0x%08X\n", processor.PC);
		return; // 단순 무시하고 종료 판단은 main() 루프에서
	}

	// Instruction Register에 비트 저장
	// 8비트(1바이트)씩 나눠 메모리에 저장되어 있는 명령어 IR에 fetch
	processor.IR = (Memory[processor.PC + 3] << 24) |
		(Memory[processor.PC + 2] << 16) |
		(Memory[processor.PC + 1] << 8) |
		(Memory[processor.PC]);

	fetched_inst_cnt++;

	//printf("[IF] Fetch: PC=0x%08X IR=0x%08X ", processor.PC, processor.IR);

	uint32_t inst = processor.IR; // 현재 명령어



	// branch 명령어 taken 여부에 따른 pc 값 update (BTFN)
	if ((inst >> 26 == 0x04 || inst >> 26 == 0x05) && predictBranchTaken(inst)) {
		pc_seq = processor.PC + 4; // branch prediction 실패 시 jump 할 주소 저장
		int16_t offset = (int16_t)(inst & 0xFFFF);
		processor.PC = processor.PC + 4 + (offset << 2);
		//printf("\nPredicted branch target addr: PC=0x%08X\n", processor.PC);
	}
	else {
		//printf("\n");
		processor.PC = processor.PC + 4;
	}

	// ID로 래치 넘겨주기
	if_id.output.pc_next = processor.PC;
	if_id.output.inst_mem = processor.IR;
}




void ID() {
	// nop 명령어 처리
	if (if_id.input.inst_mem == 0x00000000) {
		nop_cnt++;
		id_ex.output.inst_mem = 0;
		id_ex.output.ctrl = NULL;
		//printf("[ID] NOP\n");
		return;
	}

	// 각 필드 추출
	uint32_t opcode = (if_id.input.inst_mem >> 26) & 0x3F;
	uint32_t rs = (if_id.input.inst_mem >> 21) & 0x1F;
	uint32_t rt = (if_id.input.inst_mem >> 16) & 0x1F;
	uint32_t rd = (if_id.input.inst_mem >> 11) & 0x1F;
	uint32_t shamt = (if_id.input.inst_mem >> 6) & 0x1F;
	uint32_t funct = if_id.input.inst_mem & 0x3F;
	int32_t sign_ext_imm = (int16_t)(if_id.input.inst_mem & 0xFFFF);


	// output 래치로 EX stage에 데이터 전달
	id_ex.output.rs = rs;
	id_ex.output.rt = rt;
	id_ex.output.shamt = shamt;
	id_ex.output.read_data1 = processor.R[rs];
	id_ex.output.read_data2 = processor.R[rt];
	id_ex.output.sign_ext_imm = sign_ext_imm;
	id_ex.output.funct = funct;
	id_ex.output.inst_mem = if_id.input.inst_mem;
	id_ex.output.pc_next = if_id.input.pc_next;

	// R-type
	if (opcode == 0x00) {
		id_ex.output.write_reg = rd;
		R_cnt++;
	}

	// J-type
	else if (opcode == 0x02 || opcode == 0x03) {
		// j, jal은 EX()에서 처리
		id_ex.output.write_reg = 31;
		J_cnt++;
	}

	// I-type
	else {
		if (opcode == 0x04 || opcode == 0x05 || opcode == 0x2B) {
			id_ex.output.write_reg = -1;
		}
		else {
			id_ex.output.write_reg = rt;
		}
		I_cnt++;
		if (opcode == 0x23) { // lw
			lw_cnt++;
		}
		else if (opcode == 0x2B) { // sw
			sw_cnt++;
		}
	}

	id_ex.output.ctrl = setControlSignals(opcode, funct);
	//printf("Control signals set: regDst=%d, regWrite=%d, aluCtrl=%d, aluOp=%d, aluSrc=%d, memRead=%d, memWrite=%d, memToReg=%d, jump=%d, branch=%d\n",
	//	id_ex.output.ctrl->regDst, id_ex.output.ctrl->regWrite,
	//	id_ex.output.ctrl->aluCtrl, id_ex.output.ctrl->aluOp,
	//	id_ex.output.ctrl->aluSrc, id_ex.output.ctrl->memRead,
	//	id_ex.output.ctrl->memWrite, id_ex.output.ctrl->memToReg,
	//	id_ex.output.ctrl->jump, id_ex.output.ctrl->branch);

	// stall 감지 및 처리 (load-use hazard)
	if (id_ex.input.ctrl &&                                // EX에 있는 명령어가
		id_ex.input.ctrl->memToReg &&                      // load 명령어이며
		id_ex.input.write_reg != 0 &&                      // 목적 레지스터가 $zero가 아니고
		(id_ex.input.write_reg == rs || id_ex.input.write_reg == rt)) {
		// Stall 발생 -> nop 삽입
		id_ex.output.inst_mem = 0;
		id_ex.output.ctrl = NULL;
		stall = 1;

		if (stall)	//printf("[ID] [STALL]\n");
		stall_inst_cnt++;

		return; // ID 종료
	}

	// 명령어 타입에 따라 rd 출력 처리
	if (opcode == 0x00) { // R-type
		//printf("[ID] Decoded: opcode=0x%02X rs=R[%d] rt=R[%d] rd=R[%d] imm=0x%08X write_reg=R[%d]\n",
		//	opcode, rs, rt, rd, (uint32_t)sign_ext_imm, id_ex.output.write_reg);
	}
	else if (opcode == 0x02 || opcode == 0x03) { // J-type
		//printf("[ID] Decoded: opcode=0x%02X (J-type) rs=R[%d] rt=R[%d] rd=-- imm=0x%08X write_reg=R[%d]\n",
		//	opcode, rs, rt, (uint32_t)sign_ext_imm, id_ex.output.write_reg);
	}
	else { // I-type
		//printf("[ID] Decoded: opcode=0x%02X (I-type) rs=R[%d] rt=R[%d] rd=-- imm=0x%08X write_reg=R[%d]\n",
		//	opcode, rs, rt, (uint32_t)sign_ext_imm, id_ex.output.write_reg);
	}

	//printf("[ID] rs value = %08X, rt value = %08X\n", processor.R[rs], processor.R[rt]);
}




void EX() {
	// NOP 또는 무효 명령어인 경우 처리
	if (id_ex.input.inst_mem == 0x00000000 || id_ex.input.ctrl == NULL) {
		ex_mem.output.ctrl = NULL;
		ex_mem.output.rd = -1;
		//printf("[EX] NOP\n");
		return;
	}

	// 연산 결과 설정
	uint32_t alu_result = 0;
	int opcode = (id_ex.input.inst_mem >> 26) & 0x3F;
	int funct = id_ex.input.funct;

	// 연산 입력값 설정
	uint32_t read_data1 = id_ex.input.read_data1;
	uint32_t read_data2 = id_ex.input.read_data2;

	// forwarding 감지 및 처리 =========================================================
	forwardingInfo f = detectForwarding(id_ex.input, ex_mem.input, mem_wb.input);

	// rs forwarding - ALU 입력용
	if (f.forward_rs == 1) { // EX/MEM forwarding
		read_data1 = ex_mem.input.alu_result;
	}
	else if (f.forward_rs == 2) { // MEM/WB forwarding
		if (mem_wb.input.ctrl && mem_wb.input.ctrl->memToReg) {
			read_data1 = mem_wb.input.mem_data; // memToReg가 1이면 메모리에서 로드한 값 사용
		}
		else {
			read_data1 = mem_wb.input.alu_result; // memToReg가 0이면 ALU 연산 값 사용
		}
	}

	// rt forwarding - 다음 단계 전파용 (sw에서 메모리에 쓸 데이터)
	uint32_t rt_value = id_ex.input.read_data2;
	if (f.forward_rt == 1) {
		rt_value = ex_mem.input.alu_result;
	}
	else if (f.forward_rt == 2) {
		if (mem_wb.input.ctrl && mem_wb.input.ctrl->memToReg) {
			rt_value = mem_wb.input.mem_data;
		}
		else {
			rt_value = mem_wb.input.alu_result;
		}
	}

	// ALUSrc MUX 역할 - ALU 두 번째 입력 결정
	if (id_ex.input.ctrl->aluSrc == 1) {
		// immediate 값 사용 (lw, sw, addi 등)
		read_data2 = id_ex.input.sign_ext_imm;
	}
	else {
		// rt 레지스터 값 사용 (R-type, branch 등)
		// rt forwarding도 적용
		if (f.forward_rt == 1) {
			read_data2 = ex_mem.input.alu_result;
		}
		else if (f.forward_rt == 2) {
			if (mem_wb.input.ctrl && mem_wb.input.ctrl->memToReg) {
				read_data2 = mem_wb.input.mem_data;
			}
			else {
				read_data2 = mem_wb.input.alu_result;
			}
		}
	}
	// forwarding 감지 및 처리 =========================================================


	// ALU 연산
	if (id_ex.input.ctrl->aluOp == 2) {  // R-type
		if (funct == 0x20 || funct == 0x21) { // add, addu
			alu_result = read_data1 + read_data2;
		}
		else if (funct == 0x22 || funct == 0x23) { // sub, subu
			alu_result = read_data1 - read_data2;
		}
		else if (funct == 0x24) { // and
			alu_result = read_data1 & read_data2;
		}
		else if (funct == 0x25) { // or
			alu_result = read_data1 | read_data2;
		}
		else if (funct == 0x2A) { // slt
			alu_result = ((int32_t)read_data1 < (int32_t)read_data2) ? 1 : 0;
		}
		else if (funct == 0x08) { // jr
			ex_mem.output.alu_result = 0;              // 의미 없음이지만 초기화
			ex_mem.output.rt_value = 0;
			ex_mem.output.rd = -1;
			ex_mem.output.ctrl = NULL;                 // WB 안 함
			processor.PC = read_data1;
			return;
		}
		else if (funct == 0x09) { // jalr
			alu_result = id_ex.input.pc_next;
			ex_mem.output.alu_result = alu_result;
			ex_mem.output.rt_value = read_data2;
			ex_mem.output.rd = 31;
			ex_mem.output.ctrl = id_ex.input.ctrl;
			processor.PC = read_data1;
			return;
		}
		else if (funct == 0x00) { // sll
			alu_result = read_data2 << id_ex.input.shamt;
		}
		else if (funct == 0x02) { // srl
			alu_result = read_data2 >> id_ex.input.shamt;
		}
		else if (funct == 0x03) { // sra
			alu_result = (int32_t)read_data2 >> id_ex.input.shamt; // sign-extended right shift
		}
		else if (funct == 0x26) { // xor
			alu_result = read_data1 ^ read_data2;
		}
		else {
			//printf("\tUnsupported R-type funct: 0x%02X\n", funct);
		}
	}
	else if (id_ex.input.ctrl->aluOp == 0 && !(id_ex.input.ctrl->jump)) {  // I-type
		if (opcode == 0x08 || opcode == 0x09) { // addi, addiu
			alu_result = read_data1 + read_data2;
			//printf("[EX-addi] R[%d] = R[%d](0x%08X) + imm(0x%08X) = 0x%08X\n",
			//	id_ex.input.rt, id_ex.input.rs, read_data1, id_ex.input.sign_ext_imm,
			//	read_data1 + id_ex.input.sign_ext_imm);
		}
		else if (opcode == 0x0C) { // andi
			alu_result = read_data1 & (id_ex.input.sign_ext_imm & 0xFFFF);
		}
		else if (opcode == 0x0D) { // ori
			alu_result = read_data1 | (id_ex.input.sign_ext_imm & 0xFFFF);
		}
		else if (opcode == 0x0A) { // slti
			alu_result = ((int32_t)read_data1 < (int32_t)id_ex.input.sign_ext_imm) ? 1 : 0;
		}
		else if (opcode == 0x0F) { // lui
			alu_result = id_ex.input.sign_ext_imm << 16;
		}
		else if (opcode == 0x23 || opcode == 0x2B) { // lw, sw
			alu_result = read_data1 + read_data2;
		}
	}
	else if (id_ex.input.ctrl->aluOp == 1) { // branch
		// branch 명령어에도 forwarding 적용
		if (f.forward_rs == 1) read_data1 = ex_mem.input.alu_result;
		else if (f.forward_rs == 2) read_data1 = mem_wb.input.ctrl->memToReg ? mem_wb.input.mem_data : mem_wb.input.alu_result;

		if (f.forward_rt == 1) read_data2 = ex_mem.input.alu_result;
		else if (f.forward_rt == 2) read_data2 = mem_wb.input.ctrl->memToReg ? mem_wb.input.mem_data : mem_wb.input.alu_result;


		//printf("[EX-branch] rs=R[%d]=0x%08X\n", id_ex.input.rs, read_data1);
		alu_result = read_data1 - read_data2;

		int actually_taken = (opcode == 0x04 && alu_result == 0) ||
			(opcode == 0x05 && alu_result != 0);

		int predicted_taken = predictBranchTaken(id_ex.input.inst_mem);

		int32_t offset = id_ex.input.sign_ext_imm << 2;

		// 예측 실패 → flush + PC 수정
		if (actually_taken != predicted_taken) {
			//printf("[EX] Branch misprediction → Flush\n");

			uint32_t pc_mispred = id_ex.input.pc_next;
			flush_if_id_and_id_ex();
			fetched_inst_cnt -= 2;

			// ex_mem 래치 무효화
			memset(&ex_mem.input, 0, sizeof(ex_mem.input));
			ex_mem.input.ctrl = NULL;
			ex_mem.input.rd = -1;

			if (actually_taken) { // 실제 branch 결과는 taken일 때 : PC = IF에서 설정한 branch target addr(PC + 4 + offset, pc_next)로 설정
				processor.PC = pc_mispred + offset;
			}
			else { // 실제 branch 결과는 not taken일 때 : PC = PC + 4
				processor.PC = pc_seq;
			}

			//printf("[EX] PC 수정: New PC=0x%08X (after MISPREDICT)\n", processor.PC);
		}
		else {
			// 예측 성공 → PC 수정 없음, flush 없음
			//printf("[EX] Branch prediction OK → no PC change\n");
		}

		//printf("[EX] Branch %s → Predicted: %s | Actual: %s | rs=R[%d]=%08x, rt=R[%d]=%08x\n",
		//	(opcode == 0x04) ? "BEQ" : "BNE",
		//	predicted_taken ? "TAKEN" : "NOT TAKEN",
		//	actually_taken ? "TAKEN" : "NOT TAKEN",
		//	id_ex.input.rs, read_data1, id_ex.input.rt, read_data2);

		// 공통적으로 pipeline 결과 무효화 (분기 명령은 WB 안 함)
		ex_mem.output.alu_result = 0;
		ex_mem.output.rt_value = 0;
		ex_mem.output.rd = -1;
		ex_mem.output.ctrl = NULL;

		branch_cnt++;
		return;
	}
	if (id_ex.input.ctrl->jump) { // J-type
		if (opcode == 0x03) { // jal
			ex_mem.output.alu_result = id_ex.input.pc_next;   // R[31]에 저장할 return address
			ex_mem.output.rt_value = 0;
			ex_mem.output.rd = 31;                              // R[31]
			ex_mem.output.ctrl = id_ex.input.ctrl;            // WB 수행
			uint32_t target = (id_ex.input.pc_next & 0xF0000000) |
				((id_ex.input.inst_mem & 0x03FFFFFF) << 2);
			processor.PC = target;
			//printf("[EX] jal: target=0x%08X\n", target);
			return;
		}
		else if (opcode == 0x02) { // j
			ex_mem.output.alu_result = 0;
			ex_mem.output.rt_value = 0;
			ex_mem.output.rd = -1;
			ex_mem.output.ctrl = NULL;                          // WB 안 함
			uint32_t target = (id_ex.input.pc_next & 0xF0000000) |
				((id_ex.input.inst_mem & 0x03FFFFFF) << 2);
			processor.PC = target;
			//printf("[EX] j: target=0x%08X\n", target);
			return;
		}
	}

	//printf("[EX] ALU result = 0x%08X\n", alu_result);


	//printf("[EX] rs=%d, rt=%d, write_reg(rd)=%d\n", id_ex.input.rs, id_ex.input.rt, id_ex.input.write_reg);
	//printf("     read_data1=0x%08X\n", read_data1);

	//if (f.forward_rs == 1) //printf("     [FWD_RS = EX/MEM]\n");
	//else if (f.forward_rs == 2) //printf("     [FWD_RS = MEM/WB]\n");

	//printf("     read_data2=0x%08X\n", read_data2);

	//if (id_ex.input.ctrl->aluSrc == 0) {
	//	if (f.forward_rt == 1) //printf("     [FWD_RT = EX/MEM]\n");
	//	else if (f.forward_rt == 2) //printf("     [FWD_RT = MEM/WB]\n");
	//}
	

	// 결과를 다음 래치로 전달
	ex_mem.output.alu_result = alu_result;
	ex_mem.output.rt_value = rt_value;
	ex_mem.output.rd = id_ex.input.write_reg;
	ex_mem.output.ctrl = id_ex.input.ctrl;
}



void MEM() {
	// NOP (valid?) 명령어 처리
	if (ex_mem.input.ctrl == NULL) {
		mem_wb.output.ctrl = NULL;
		mem_wb.output.write_reg = 0;
		//printf("[MEM] NOP\n");
		return;
	}

	uint32_t result = ex_mem.input.alu_result;
	uint32_t write_data = ex_mem.input.rt_value;
	uint32_t mem_data = 0;
	uint32_t addr = result;

	if (ex_mem.input.ctrl->memRead) {
		// 메모리 읽기 (LW)
		// 캐시에서 데이터 load
		mem_data = cache_read(addr);
	}

	else if (ex_mem.input.ctrl->memWrite) {
		// 메모리 쓰기 (SW)
		// 캐시에서 데이터 write
		cache_write(addr, write_data);
	}

	// MEM/WB 단계로 전달
	mem_wb.output.alu_result = ex_mem.input.alu_result;
	mem_wb.output.mem_data = mem_data;
	mem_wb.output.write_reg = ex_mem.input.rd;
	mem_wb.output.ctrl = ex_mem.input.ctrl;

	//if (ex_mem.input.ctrl->memRead)
		//printf("[MEM] mem_read=0x%08X\n", mem_data);
	//else if (ex_mem.input.ctrl->memWrite)
		//printf("[MEM] mem_write=0x%08X\n", write_data);
	//else
		//printf("[MEM] (no memory access)\n");

}

void WB() {
	// NOP (valid?) 명령어 또는 WB 단계를 거치지 않는 명령어 처리
	if (mem_wb.input.ctrl == NULL) {
		//printf("[WB] NOP\n");
		return;
	}

	// regWrite 제어 신호에 따라 레지스터에 쓰기
	if (mem_wb.input.ctrl->regWrite) {
		uint32_t write_val;

		// memToReg MUX: 메모리에서 가져온 값인지, ALU 결과인지 선택
		if (mem_wb.input.ctrl->memToReg) {
			write_val = mem_wb.input.mem_data;  // lw
		}
		else {
			write_val = mem_wb.input.alu_result;  // alu
		}

		// write_reg에 값 쓰기
		// R[0]은 항상 0 : 쓰면 안 됨
		if (mem_wb.input.write_reg != 0) {
			processor.R[mem_wb.input.write_reg] = write_val;
			//printf("[WB] WRITE: R[%d] = 0x%08X\n", mem_wb.input.write_reg, write_val);
			wb_cnt++;
		}
		else {
			//printf("[WB] SKIP: write to R[0] not allowed\n");
		}

		//printf("[WB] write R[%d] = 0x%08X\n", mem_wb.input.write_reg, write_val);

		// 유효 명령어일 때만 inst_cnt 증가
	}
	else {
		//printf("[WB] (no write)\n");
	}
}

// inst_cnt 계산시에 fetch한 instruction 개수 - stall의 cnt를 계산
// nop는 stall이 아닌 instruction으로 취급하기

// 최종 processing state
void printState() {
	int inst_cnt = fetched_inst_cnt - stall_inst_cnt; // 실제 실행된 유효한 명령어 개수
	double cpi = (double)cycle_cnt / inst_cnt;
	double speedup = (double)inst_cnt / cycle_cnt;

	printf("\n\n=========== Application Execution Information ===========\n");
	printf("Total of Fetched Instruction : %d\n", inst_cnt);
	printf("Total of Clock cycle : %d\n\n", cycle_cnt);

	printf("Total of R-type Instruction : %d\n", R_cnt);
	printf("Total of I-type Instruction : %d\n", I_cnt);
	printf("Total of J-type Instruction : %d\n", J_cnt);
	printf("Total of store word Instruction : %d\n", sw_cnt);
	printf("Total of load word Instruction : %d\n", lw_cnt);
	printf("Total of NOP instruction : %d\n", nop_cnt);
	printf("Total of write back number : %d\n\n", wb_cnt);

	printf("\n[ Result value : %d ]\n\n", processor.R[2]);

	printf("memory access : %d\n", lw_cnt + sw_cnt);
	printf("branch instruction : %d\n", branch_cnt);
	printf("register operations : %d\n", R_cnt + I_cnt + J_cnt - lw_cnt - sw_cnt);
	
	// CPI = 총 명령어 개수 / 실행 완료된 유효한 명령어 개수
	printf("CPI : %3.3f\n", cpi);
	printf("SpeedUp : %3.3f\n\n", speedup);

	printf("cache hit : %d\n", cache_hit_cnt);
	printf("cache miss : %d\n", cache_miss_cnt);
	printf("cold miss : %d\n", cold_miss_cnt);
	printf("conflict miss : %d\n", conflict_miss_cnt);
	printf("=========================================================");
}