/*
*  myfs.c - Implementacao do sistema de arquivos MyFS
*
*  Autores: SUPER_PROGRAMADORES_C
*  Projeto: Trabalho Pratico II - Sistemas Operacionais
*  Organizacao: Universidade Federal de Juiz de Fora
*  Departamento: Dep. Ciencia da Computacao
*
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "myfs.h"
#include "vfs.h"
#include "inode.h"
#include "util.h"

//Declaracoes globais
//...
//...
#define MYFS_ID 1
#define MYFS_MAGIC 0x4D594653

typedef struct
{
    int emUso;
    int tipo;
    unsigned int numeroInode;
    unsigned int cursor;
} MyFSDescritor;


static MyFSDescritor tabelaFD[MAX_FDS];

unsigned int myfsNumInodes = 0;
unsigned int myfsInicioMapa = 0;
unsigned int myfsSetoresMapa = 0;
unsigned int myfsInicioDados = 0;
unsigned int myfsSetoresPorBloco = 0;

unsigned int tamanhoBloco = 0;
unsigned int totalBlocos = 0;
int descritoresAbertos = 0;

Disk *discoMontado = NULL;

static FSInfo myFSInfo;

static int myFSAllocBlock(unsigned int *endereco)
{
    unsigned char setor[DISK_SECTORDATASIZE];

    if (discoMontado == NULL || endereco == NULL)
        return -1;

    for (unsigned int i = 0; i < totalBlocos; i++)
    {
        unsigned int setorMapa = myfsInicioMapa + i / DISK_SECTORDATASIZE;
        unsigned int posicao = i % DISK_SECTORDATASIZE;

        if (diskReadSector(discoMontado, setorMapa, setor) < 0)
            return -1;

        if (setor[posicao] == 0)
        {
            setor[posicao] = 1;

            if (diskWriteSector(discoMontado, setorMapa, setor) < 0)
                return -1;

            *endereco = myfsInicioDados + i * myfsSetoresPorBloco;
            return 0;
        }
    }

    return -1;
}


static int myFSGetName(const char *path, char *nome)
{
    if (path == NULL || nome == NULL || path[0] == '\0')
        return -1;

    const char *inicio = strrchr(path, '/');

    if (inicio != NULL)
        inicio++;
    else
        inicio = path;

    if (inicio[0] == '\0')
        return -1;

    unsigned int tamanho = strlen(inicio);

    if (tamanho > MAX_FILENAME_LENGTH ||
        strcmp(inicio, ".") == 0 ||
        strcmp(inicio, "..") == 0)
        return -1;

    strcpy(nome, inicio);
    return 0;
}

static int myFSGetFreeFD(void)
{
    for (int i = 0; i < MAX_FDS; i++)
    {
        if (!tabelaFD[i].emUso)
            return i + 1;
    }

    return -1;
}

// Funcao para verificacao se o sistema de arquivos está ocioso, ou seja,
// se nao ha quisquer descritores de arquivos em uso atualmente. Retorna
// um positivo se ocioso ou, caso contrario, 0.
int myFSIsIdle(Disk *d)
{
	if (descritoresAbertos == 0)
		return 1;
	return 0;
}

// Funcao para formatacao de um disco com o novo sistema de arquivos
// com tamanho de blocos igual a blockSize. Retorna o numero total de
// blocos disponiveis no disco, se formatado com sucesso. Caso contrario,
// retorna -1.
int myFSFormat(Disk *d, unsigned int blockSize)
{
	if (!d || blockSize == 0 || blockSize % DISK_SECTORDATASIZE != 0)
	{
		return -1;
	}

	unsigned long totalSetores = diskGetNumSectors(d);
	unsigned int setoresInodes = totalSetores / 32;

	if (setoresInodes < 1)
	{
		setoresInodes = 1;
	}

	unsigned int numInodes = setoresInodes * inodeNumInodesPerSector();
	unsigned int setoresPorBloco = blockSize / DISK_SECTORDATASIZE;
	unsigned long maxBlocos = totalSetores / setoresPorBloco;
	unsigned int setoresMapa = (maxBlocos + DISK_SECTORDATASIZE - 1) / DISK_SECTORDATASIZE;
	unsigned int inicioMapa = inodeAreaBeginSector() + setoresInodes;
	unsigned int inicioDados = inicioMapa + setoresMapa;

	if (inicioDados + setoresPorBloco > totalSetores)
	{
		return -1;
	}

	unsigned int totalBlocos = (totalSetores - inicioDados) / setoresPorBloco;
	unsigned char setor[DISK_SECTORDATASIZE];

	memset(setor, 0, sizeof(setor));
	unsigned int superbloco[8] = {MYFS_MAGIC, blockSize, totalBlocos, numInodes, setoresInodes, inicioMapa, setoresMapa, inicioDados};

	for (int a = 0; a < 8; a++)
	{
		ul2char(superbloco[a], &setor[a * sizeof(unsigned int)]);
	}

	if (diskWriteSector(d, 0, setor) < 0)
	{
		return -1;
	}

	for (unsigned int n = 1; n <= numInodes; n++)
	{
		Inode *inode = inodeCreate(n, d);

		if (!inode)
		{
			return -1;
		}
		free(inode);
	}

	memset(setor, 0, sizeof(setor));

	for (unsigned int s = 0; s < setoresMapa; s++)
	{
		if (diskWriteSector(d, inicioMapa + s, setor) < 0)
		{
			return -1;
		}
	}

	if (diskReadSector(d, inicioMapa, setor) < 0)
{
    return -1;
}

setor[0] |= 0x01;

if (diskWriteSector(d, inicioMapa, setor) < 0)
{
    return -1;
}

	Inode *raiz = inodeCreate(1, d);

	if (!raiz)
	{
		return -1;
	}

	inodeSetFileType(raiz, FILETYPE_DIR);
	inodeSetFileSize(raiz, 0);
	inodeSetRefCount(raiz, 1);

	if (inodeAddBlock(raiz, inicioDados) < 0)
{
    free(raiz);
    return -1;
}

memset(setor, 0, sizeof(setor));

for (unsigned int s = 0; s < setoresPorBloco; s++)
{
    if (diskWriteSector(d, inicioDados + s, setor) < 0)
    {
        free(raiz);
        return -1;
    }
}

	int resultado = inodeSave(raiz);

	free(raiz);

	if (resultado < 0)
	{
	return -1;
}

	return totalBlocos;
}

// Funcao para montagem/desmontagem do sistema de arquivos, se possível.
// Na montagem (x=1) e' a chance de se fazer inicializacoes, como carregar
// o superbloco na memoria. Na desmontagem (x=0), quaisquer dados pendentes
// de gravacao devem ser persistidos no disco. Retorna um positivo se a
// montagem ou desmontagem foi bem sucedida ou, caso contrario, 0.
int myFSxMount(Disk *d, int x)
{
	unsigned char setor[DISK_SECTORDATASIZE];

	if (x == 1)
	{
		if (d == NULL)
		{
			return 0;
		}

		if (discoMontado != NULL)
		{
			return 0;
		}

		if (diskReadSector(d, 0, setor) < 0)
		{
			return 0;
		}

		unsigned int magic;
char2ul(&setor[0], &magic);      
if (magic != MYFS_MAGIC)         
{
    return 0;                   
}
char2ul(&setor[4], &tamanhoBloco);
char2ul(&setor[8], &totalBlocos);

unsigned int setoresInodes;

char2ul(&setor[12], &myfsNumInodes);
char2ul(&setor[16], &setoresInodes);
char2ul(&setor[20], &myfsInicioMapa);
char2ul(&setor[24], &myfsSetoresMapa);
char2ul(&setor[28], &myfsInicioDados);

myfsSetoresPorBloco = tamanhoBloco / DISK_SECTORDATASIZE;

if (tamanhoBloco < DISK_SECTORDATASIZE ||
    tamanhoBloco % DISK_SECTORDATASIZE != 0 ||
    totalBlocos == 0)
{
    return 0;
}
descritoresAbertos = 0;
memset(tabelaFD, 0, sizeof(tabelaFD));
		discoMontado = d;
		return 1;
	}
	else
	{
		if (d == NULL || d != discoMontado)
{
	return 0;
}

		discoMontado = NULL;
		return 1;
	}
}

// Funcao para abertura de um arquivo, a partir do caminho especificado
// em path, no disco montado especificado em d, no modo Read/Write,
// criando o arquivo se nao existir. Retorna um descritor de arquivo,
// em caso de sucesso. Retorna -1, caso contrario.
int myFSOpen(Disk *d, const char *path)
{
	 char nome[MAX_FILENAME_LENGTH + 1];
    unsigned char setor[DISK_SECTORDATASIZE];
    unsigned int numeroInode;
    unsigned int totalEntradas;
    unsigned int endereco;
    int fd;

    if (d == NULL || d != discoMontado || path == NULL)
        return -1;

    if (myFSGetName(path, nome) < 0)
        return -1;

    fd = myFSGetFreeFD();

    if (fd < 0)
        return -1;

    Inode *raiz = inodeLoad(1, d);

    if (raiz == NULL)
        return -1;

    unsigned int tamanhoDiretorio = inodeGetFileSize(raiz);

    if (tamanhoDiretorio % 260 != 0)
    {
        free(raiz);
        return -1;
    }

    totalEntradas = tamanhoDiretorio / 260;

    /* Procura o arquivo no diretorio raiz */
    for (unsigned int i = 0; i < totalEntradas; i++)
    {
        unsigned int bloco = inodeGetBlockAddr(raiz, i);

        if (bloco == 0 ||
            diskReadSector(d, bloco, setor) < 0)
        {
            free(raiz);
            return -1;
        }

        char nomeArmazenado[MAX_FILENAME_LENGTH + 1];

        char2ul(&setor[0], &numeroInode);

        memcpy(nomeArmazenado, &setor[4],
               MAX_FILENAME_LENGTH + 1);

        nomeArmazenado[MAX_FILENAME_LENGTH] = '\0';

        if (strcmp(nome, nomeArmazenado) == 0)
        {
            Inode *arquivo = inodeLoad(numeroInode, d);

            free(raiz);

            if (arquivo == NULL ||
                inodeGetFileType(arquivo) != FILETYPE_REGULAR)
            {
                if (arquivo != NULL)
                    free(arquivo);

                return -1;
            }

            tabelaFD[fd - 1].emUso = 1;
            tabelaFD[fd - 1].tipo = FILETYPE_REGULAR;
            tabelaFD[fd - 1].numeroInode = numeroInode;
            tabelaFD[fd - 1].cursor = 0;

            descritoresAbertos++;

            free(arquivo);
            return fd;
        }
    }

    /* Arquivo nao encontrado: cria um novo inode */
    numeroInode = inodeFindFreeInode(2, d);

    if (numeroInode == 0)
    {
        free(raiz);
        return -1;
    }

    Inode *arquivo = inodeCreate(numeroInode, d);

    if (arquivo == NULL)
    {
        free(raiz);
        return -1;
    }

    /* Reserva o primeiro bloco do arquivo */
    if (myFSAllocBlock(&endereco) < 0 ||
        inodeAddBlock(arquivo, endereco) < 0)
    {
        free(arquivo);
        free(raiz);
        return -1;
    }

    /* Inicializa o bloco reservado */
    for (unsigned int s = 0; s < myfsSetoresPorBloco; s++)
    {
        memset(setor, 0, sizeof(setor));

        if (diskWriteSector(d, endereco + s, setor) < 0)
        {
            free(arquivo);
            free(raiz);
            return -1;
        }
    }

    inodeSetFileType(arquivo, FILETYPE_REGULAR);
    inodeSetFileSize(arquivo, 0);
    inodeSetRefCount(arquivo, 1);

    if (inodeSave(arquivo) < 0)
    {
        free(arquivo);
        free(raiz);
        return -1;
    }

    /* Reserva uma posicao para a nova entrada no diretorio */
    if (totalEntradas == 0)
    {
        endereco = inodeGetBlockAddr(raiz, 0);
    }
    else
    {
        if (myFSAllocBlock(&endereco) < 0 ||
            inodeAddBlock(raiz, endereco) < 0)
        {
            free(arquivo);
            free(raiz);
            return -1;
        }
    }

    memset(setor, 0, sizeof(setor));

    ul2char(numeroInode, &setor[0]);
    memcpy(&setor[4], nome, strlen(nome) + 1);

    if (diskWriteSector(d, endereco, setor) < 0)
    {
        free(arquivo);
        free(raiz);
        return -1;
    }

    inodeSetFileSize(raiz, (totalEntradas + 1) * 260);

    if (inodeSave(raiz) < 0)
    {
        free(arquivo);
        free(raiz);
        return -1;
    }

    tabelaFD[fd - 1].emUso = 1;
    tabelaFD[fd - 1].tipo = FILETYPE_REGULAR;
    tabelaFD[fd - 1].numeroInode = numeroInode;
    tabelaFD[fd - 1].cursor = 0;

    descritoresAbertos++;

    free(arquivo);
    free(raiz);

    return fd;
}
	
//Funcao para a leitura de um arquivo, a partir de um descritor de arquivo
//existente. Os dados devem ser lidos a partir da posicao atual do cursor
//e copiados para buf. Terao tamanho maximo de nbytes. Ao fim, o cursor
//deve ter posicao atualizada para que a proxima operacao ocorra a partir
//do próximo byte apos o ultimo lido. Retorna o numero de bytes
//efetivamente lidos em caso de sucesso ou -1, caso contrario.
int myFSRead (int fd, char *buf, unsigned int nbytes) {
	  if (fd < 1 || fd > MAX_FDS || buf == NULL)
        return -1;

    MyFSDescritor *descritor = &tabelaFD[fd - 1];

    if (!descritor->emUso || descritor->tipo != FILETYPE_REGULAR)
        return -1;

    Inode *arquivo = inodeLoad(descritor->numeroInode, discoMontado);

    if (arquivo == NULL)
        return -1;

    unsigned int tamanho = inodeGetFileSize(arquivo);
    unsigned int cursor = descritor->cursor;

    if (cursor >= tamanho || nbytes == 0)
    {
        free(arquivo);
        return 0;
    }

    unsigned int restantes = tamanho - cursor;
    unsigned int quantidade = nbytes < restantes ? nbytes : restantes;
    unsigned int lidos = 0;

    while (lidos < quantidade)
    {
        unsigned int posicao = cursor + lidos;
        unsigned int numeroBloco = posicao / tamanhoBloco;
        unsigned int deslocamento = posicao % tamanhoBloco;

        unsigned int endereco = inodeGetBlockAddr(arquivo, numeroBloco);

        if (endereco == 0)
        {
            free(arquivo);
            return -1;
        }

        unsigned int setorBloco = deslocamento / DISK_SECTORDATASIZE;
        unsigned int offsetSetor = deslocamento % DISK_SECTORDATASIZE;

        unsigned char setor[DISK_SECTORDATASIZE];

        if (diskReadSector(discoMontado, endereco + setorBloco, setor) < 0)
        {
            free(arquivo);
            return -1;
        }

        unsigned int copia = DISK_SECTORDATASIZE - offsetSetor;

        if (copia > quantidade - lidos)
            copia = quantidade - lidos;

        memcpy(buf + lidos, setor + offsetSetor, copia);
        lidos += copia;
    }

    descritor->cursor += lidos;

    free(arquivo);
    return lidos;
}

//Funcao para a escrita de um arquivo, a partir de um descritor de arquivo
//existente. Os dados de buf sao copiados para o disco a partir da posição
//atual do cursor e terao tamanho maximo de nbytes. Ao fim, o cursor deve
//ter posicao atualizada para que a proxima operacao ocorra a partir do
//proximo byte apos o ultimo escrito. Retorna o numero de bytes
//efetivamente escritos em caso de sucesso ou -1, caso contrario
int myFSWrite (int fd, const char *buf, unsigned int nbytes) {
	  if (fd < 1 || fd > MAX_FDS || buf == NULL)
        return -1;

    MyFSDescritor *descritor = &tabelaFD[fd - 1];

    if (!descritor->emUso || descritor->tipo != FILETYPE_REGULAR)
        return -1;

    Inode *arquivo = inodeLoad(descritor->numeroInode, discoMontado);

    if (arquivo == NULL)
        return -1;

    unsigned int cursor = descritor->cursor;
    unsigned int escritos = 0;

    while (escritos < nbytes)
    {
        unsigned int posicao = cursor + escritos;
        unsigned int numeroBloco = posicao / tamanhoBloco;
        unsigned int deslocamento = posicao % tamanhoBloco;

        unsigned int endereco = inodeGetBlockAddr(arquivo, numeroBloco);

        if (endereco == 0)
        {
            if (myFSAllocBlock(&endereco) < 0 ||
                inodeAddBlock(arquivo, endereco) < 0)
            {
                break;
            }
        }

        unsigned int setorBloco = deslocamento / DISK_SECTORDATASIZE;
        unsigned int offsetSetor = deslocamento % DISK_SECTORDATASIZE;

        unsigned char setor[DISK_SECTORDATASIZE];

        if (diskReadSector(discoMontado, endereco + setorBloco, setor) < 0)
            break;

        unsigned int copia = DISK_SECTORDATASIZE - offsetSetor;

        if (copia > nbytes - escritos)
            copia = nbytes - escritos;

        memcpy(setor + offsetSetor, buf + escritos, copia);

        if (diskWriteSector(discoMontado, endereco + setorBloco, setor) < 0)
            break;

        escritos += copia;
    }

    descritor->cursor += escritos;

    if (descritor->cursor > inodeGetFileSize(arquivo))
        inodeSetFileSize(arquivo, descritor->cursor);

    inodeSave(arquivo);
    free(arquivo);

    return escritos;
}

//Funcao para fechar um arquivo, a partir de um descritor de arquivo
//existente. Retorna 0 caso bem sucedido, ou -1 caso contrario
int myFSClose (int fd) {
	 if (fd < 1 || fd > MAX_FDS)
        return -1;

    int indice = fd - 1;

    if (!tabelaFD[indice].emUso || tabelaFD[indice].tipo != FILETYPE_REGULAR)
        return -1;

    tabelaFD[indice].emUso = 0;
    descritoresAbertos--;

    return 0;
}

//Funcao para abertura de um diretorio, a partir do caminho
//especificado em path, no disco indicado por d, no modo Read/Write,
//criando o diretorio se nao existir. Retorna um descritor de arquivo,
//em caso de sucesso. Retorna -1, caso contrario.
int myFSOpenDir (Disk *d, const char *path) {
	 if (d == NULL || d != discoMontado || path == NULL)
        return -1;

    if (strcmp(path, "/") != 0)
        return -1;

    int fd = myFSGetFreeFD();

    if (fd < 0)
        return -1;

    tabelaFD[fd - 1].emUso = 1;
    tabelaFD[fd - 1].tipo = FILETYPE_DIR;
    tabelaFD[fd - 1].numeroInode = 1;
    tabelaFD[fd - 1].cursor = 0;

    descritoresAbertos++;

    return fd;
}

//Funcao para a leitura de um diretorio, identificado por um descritor
//de arquivo existente. Os dados lidos correspondem a uma entrada de
//diretorio na posicao atual do cursor no diretorio. O nome da entrada
//e' copiado para filename, como uma string terminada em \0 (max 255+1).
//O numero do inode correspondente 'a entrada e' copiado para inumber.
//Retorna 1 se uma entrada foi lida, 0 se fim de diretorio ou -1 caso
//mal sucedido
int myFSReadDir (int fd, char *filename, unsigned int *inumber) {
	  if (fd < 1 || fd > MAX_FDS || filename == NULL || inumber == NULL)
        return -1;

    MyFSDescritor *descritor = &tabelaFD[fd - 1];

    if (!descritor->emUso || descritor->tipo != FILETYPE_DIR)
        return -1;

    Inode *diretorio = inodeLoad(descritor->numeroInode, discoMontado);

    if (diretorio == NULL)
        return -1;

    unsigned int total = inodeGetFileSize(diretorio) / 260;

    if (descritor->cursor >= total)
    {
        free(diretorio);
        return 0;
    }

    unsigned int endereco = inodeGetBlockAddr(diretorio, descritor->cursor);

    unsigned char setor[DISK_SECTORDATASIZE];

    if (endereco == 0 || diskReadSector(discoMontado, endereco, setor) < 0)
    {
        free(diretorio);
        return -1;
    }

    char2ul(&setor[0], inumber);

	if (*inumber == 0) {
    descritor->cursor++;
    free(diretorio);
    return myFSReadDir(fd, filename, inumber);
}

    memcpy(filename, &setor[4], MAX_FILENAME_LENGTH + 1);
    filename[MAX_FILENAME_LENGTH] = '\0';

    descritor->cursor++;

    free(diretorio);

    return 1;
}

//Funcao para adicionar uma entrada a um diretorio, identificado por um
//descritor de arquivo existente. A nova entrada tera' o nome indicado
//por filename e apontara' para o numero de i-node indicado por inumber.
//Retorna 0 caso bem sucedido, ou -1 caso contrario.
int myFSLink (int fd, const char *filename, unsigned int inumber) {
	 if (fd < 1 || fd > MAX_FDS || filename == NULL ||
        filename[0] == '\0' || strchr(filename, '/') != NULL ||
        strlen(filename) > MAX_FILENAME_LENGTH ||
        inumber == 0 || inumber > myfsNumInodes)
        return -1;

    MyFSDescritor *descritor = &tabelaFD[fd - 1];

    if (!descritor->emUso || descritor->tipo != FILETYPE_DIR ||
        discoMontado == NULL)
        return -1;

    Inode *alvo = inodeLoad(inumber, discoMontado);
    if (alvo == NULL)
        return -1;

    Inode *raiz = inodeLoad(1, discoMontado);
    if (raiz == NULL) {
        free(alvo);
        return -1;
    }

    unsigned int total = inodeGetFileSize(raiz) / 260;
    unsigned char setor[DISK_SECTORDATASIZE];

    /* Verifica se o nome já existe. */
    for (unsigned int i = 0; i < total; i++) {
        unsigned int endereco = inodeGetBlockAddr(raiz, i);

        if (endereco == 0 ||
            diskReadSector(discoMontado, endereco, setor) < 0) {
            free(raiz);
            free(alvo);
            return -1;
        }

        unsigned int inodeAtual;
        char2ul(&setor[0], &inodeAtual);

        if (inodeAtual != 0 &&
            strcmp((char *)&setor[4], filename) == 0) {
            free(raiz);
            free(alvo);
            return -1;
        }
    }

    unsigned int endereco;

    if (total == 0) {
        endereco = inodeGetBlockAddr(raiz, 0);
    } else {
        if (myFSAllocBlock(&endereco) < 0 ||
            inodeAddBlock(raiz, endereco) < 0) {
            free(raiz);
            free(alvo);
            return -1;
        }
    }

    if (endereco == 0) {
        free(raiz);
        free(alvo);
        return -1;
    }

    memset(setor, 0, sizeof(setor));
    ul2char(inumber, (char *)&setor[0]);
    strcpy((char *)&setor[4], filename);

    if (diskWriteSector(discoMontado, endereco, setor) < 0) {
        free(raiz);
        free(alvo);
        return -1;
    }

    inodeSetFileSize(raiz, (total + 1) * 260);
    if (inodeSave(raiz) < 0) {
        free(raiz);
        free(alvo);
        return -1;
    }

    inodeSetRefCount(alvo, inodeGetRefCount(alvo) + 1);
    int resultado = inodeSave(alvo);

    free(raiz);
    free(alvo);

    return resultado < 0 ? -1 : 0;
}

//Funcao para remover uma entrada existente em um diretorio, 
//identificado por um descritor de arquivo existente. A entrada e'
//identificada pelo nome indicado em filename. Retorna 0 caso bem
//sucedido, ou -1 caso contrario.
int myFSUnlink (int fd, const char *filename) {
	  if (fd < 1 || fd > MAX_FDS || filename == NULL ||
        filename[0] == '\0' || strchr(filename, '/') != NULL)
        return -1;

    MyFSDescritor *descritor = &tabelaFD[fd - 1];

    if (!descritor->emUso || descritor->tipo != FILETYPE_DIR ||
        discoMontado == NULL)
        return -1;

    Inode *raiz = inodeLoad(1, discoMontado);
    if (raiz == NULL)
        return -1;

    unsigned int total = inodeGetFileSize(raiz) / 260;
    unsigned char setor[DISK_SECTORDATASIZE];

    for (unsigned int i = 0; i < total; i++) {
        unsigned int endereco = inodeGetBlockAddr(raiz, i);

        if (endereco == 0 ||
            diskReadSector(discoMontado, endereco, setor) < 0) {
            free(raiz);
            return -1;
        }

        unsigned int inumber;
        char2ul(&setor[0], &inumber);

        if (inumber != 0 &&
            strcmp((char *)&setor[4], filename) == 0) {

            Inode *alvo = inodeLoad(inumber, discoMontado);
            if (alvo == NULL) {
                free(raiz);
                return -1;
            }

            /* Marca a entrada como livre, sem alterar os outros blocos. */
            memset(setor, 0, 260);

            if (diskWriteSector(discoMontado, endereco, setor) < 0) {
                free(alvo);
                free(raiz);
                return -1;
            }

            unsigned int referencias = inodeGetRefCount(alvo);
            if (referencias > 0)
                inodeSetRefCount(alvo, referencias - 1);

            int resultado = inodeSave(alvo);

            free(alvo);
            free(raiz);

            return resultado < 0 ? -1 : 0;
        }
    }

    free(raiz);
    return -1;
}

//Funcao para fechar um diretorio, identificado por um descritor de
//arquivo existente. Retorna 0 caso bem sucedido, ou -1 caso contrario.	
int myFSCloseDir (int fd) {
	 if (fd < 1 || fd > MAX_FDS)
        return -1;

    MyFSDescritor *descritor = &tabelaFD[fd - 1];

    if (!descritor->emUso || descritor->tipo != FILETYPE_DIR)
        return -1;

    descritor->emUso = 0;
    descritoresAbertos--;

    return 0;
}

//Funcao para instalar seu sistema de arquivos no S.O., registrando-o junto
//ao virtual FS (vfs). Retorna um identificador unico (slot), caso
//o sistema de arquivos tenha sido registrado com sucesso.
//Caso contrario, retorna -1
int installMyFS (void) {
	myFSInfo.fsid       = MYFS_ID;
    myFSInfo.fsname     = "MyFS";
    myFSInfo.isidleFn   = myFSIsIdle;
    myFSInfo.formatFn   = myFSFormat;
    myFSInfo.xMountFn   = myFSxMount;
    myFSInfo.openFn     = myFSOpen;
    myFSInfo.readFn     = myFSRead;
    myFSInfo.writeFn    = myFSWrite;
    myFSInfo.closeFn    = myFSClose;
    myFSInfo.opendirFn  = myFSOpenDir;
    myFSInfo.readdirFn  = myFSReadDir;
    myFSInfo.linkFn     = myFSLink;
    myFSInfo.unlinkFn   = myFSUnlink;
    myFSInfo.closedirFn = myFSCloseDir;

    return vfsRegisterFS(&myFSInfo);
}
