#ifndef __LIBSND_H__
#define __LIBSND_H__

#include "../../include/mgs_type.h"
#include "../libgv/libgv.h"

#define SD_QUEUE_POOL_SIZE		3

#define SD_QTAG_EMPTY			0xFF
#define SD_QTAG_LOAD_REPLY		0x10
#define SD_QTAG_CONTROL			0xF0

typedef struct _SD_QUEUE {
	int				armed ;
	int				tag ;
	u_char			*base ;
	u_int			size ;
	u_char			*end ;
	u_char			*read ;
	u_char			*read_mark ;
	u_char			*pending ;
	u_char			*write ;
	u_char			*commit ;
	int				reserved28 ;
	int				busy ;
	int				closing ;
	int				stop_wait ;
	int				has_children ;
	int				refcount ;
	int				channel ;
} SD_QUEUE ;

typedef struct _SD_QUEUE_MSG {
	u_int	tag ;
	u_int	size ;
	u_int	reserved08 ;
	u_int	value ;
} SD_QUEUE_MSG ;

typedef char SD_QUEUE_MSG_size_check[ sizeof(SD_QUEUE_MSG) == 16 ? 1 : -1 ];

#define SD_MAX_STREAM_SLOTS		2

#define SD_STREAM_MODE_SLOT0		0x00000010U
#define SD_STREAM_MODE_SLOT1		0x00000020U

#define SD_STREAM_FLAG_AC3			0x10000000U
#define SD_STREAM_FLAG_TYPE_MASK	0x70000000U

#define SD_CTRL_FLAG_READY			0x01U
#define SD_CTRL_FLAG_HONOR_PAUSE	0x04U
#define SD_CTRL_FLAG_PAUSED			0x08U
#define SD_CTRL_FLAG_NO_FREEZE		0x40U
#define SD_CTRL_FLAG_STOP			0x80U

#define SD_STREAM_STATE_NOT_FOUND	3

#define SD_STREAM_NO_LINK			( ( u_long )1 )

typedef struct _SD_STREAM SD_STREAM ;

struct _SD_STREAM ;

typedef struct _SD_STREAM_CTRL {
	int				id ;
	int				tick_state ;
	int				tick_accum ;
	/* Until the queue opens this slot holds the disc offset the stream was
	   asked for, which is what SD_QueueOpen takes as its tag. */
	union {
		SD_QUEUE	*queue ;
		int			source ;
	} ;
	u_short			param ;
	short			sd_channel ;
	int				frozen ;
	int				last_tick ;
	u_int			mode_byte ;
	int				slot ;
	u_int			mode ;
	int				last_dequeue_tick ;
	void			*decode_buf ;
	u_int			decode_buf_size ;
	void			( *tick )( SD_STREAM *stream ) ;
} SD_STREAM_CTRL ;

struct _SD_STREAM {
	ACT_NODE		node ;
	SD_STREAM_CTRL	ctrl ;
	u_char			reserved78[ 8 ] ;
} ;

typedef struct _SD_STREAM_DRIVER {
	struct _SD_STREAM_DRIVER	*next ;
	u_int						type ;
	u_long	( *driver )( SD_STREAM_CTRL *ctrl, u_int type ) ;
} SD_STREAM_DRIVER ;


#define SD_CAPTION_SLOT_DATA_SIZE	0x1800
#define SD_CAPTION_TRACKS			2
#define SD_CAPTION_RING_SIZE		0x1400

typedef struct _SD_CAPTION_RING {
	u_int	size ;
	u_char	data[ SD_CAPTION_RING_SIZE - 4 ] ;
} SD_CAPTION_RING ;

typedef struct _SD_CAPTION_STREAM {
	ACT_NODE			node ;
	u_int				tag ;
	SD_STREAM_CTRL		*ctrl ;
	int					cap_state ;
	int					*cap_read ;
	int					*cap_cur ;
	int					*cap_mark ;
	int					*cap_end ;
	int					act_state ;
	int					*act_read ;
	int					*act_cur ;
	int					*act_mark ;
	int					*act_end ;
	int					cap_shown ;
	int					act_shown ;
	int					channel ;
	SD_CAPTION_RING		ring[ SD_CAPTION_TRACKS ] ;
	void				( *tick )( struct _SD_CAPTION_STREAM *stream ) ;
} SD_CAPTION_STREAM ;

typedef struct _SD_CAPTION_ENTRY {
	int		startTick ;
	int		endTick ;
	int		handler ;
	int		length ;
} SD_CAPTION_ENTRY ;

typedef struct _SD_VOICE_LINK {
	ACT_NODE		node ;
	u_int			tag ;
	SD_STREAM_CTRL	*ctrl ;
	u_long			handle ;
} SD_VOICE_LINK ;

#define SD_CMD_DAEMON_INIT2		0x04000002U
#define SD_CMD_DAEMON_INIT3		0x04000003U
#define SD_CMD_DAEMON_INIT4		0x04000004U
#define SD_CMD_DAEMON_INIT5		0x04000005U
#define SD_CMD_DAEMON_INIT6		0x04000006U
#define SD_CMD_DAEMON_INIT7		0x04000007U
#define SD_CMD_SET_PARAM		0x06000000U
#define SD_CMD_RESET_VOICES		0xD6000000U
#define SD_CMD_BUSY_QUERY		0x4D000000U
#define SD_CMD_PACK_READ		0x4C000002U
#define SD_CMD_BGM_SET_AT		0x89000000U

typedef struct _SD_DAEMON {
	ACT_NODE	node ;
} SD_DAEMON ;

/* Four views of one 0x68 buffer. Each tier's reserved00 prefix is what
   pushes its bitmap clear of the tiers below, so the four bitmaps never
   overlap - it is layout, not spare space. */
typedef union _SD_DAEMON_STATE {
	u_char	raw[ 0x68 ] ;
	struct {
		u_char	bitmap[ 4 ] ;
	} tier16 ;
	struct {
		u_char	reserved00[ 4 ] ;
		u_char	bitmap[ 16 ] ;
	} tier17 ;
	struct {
		u_char	reserved00[ 8 ] ;
		u_char	bitmap[ 32 ] ;
	} tier18 ;
	struct {
		u_char	reserved00[ 0x28 ] ;
		u_char	bitmap[ 56 ] ;
	} tier19 ;
} SD_DAEMON_STATE ;

typedef char SD_DAEMON_STATE_size_check[ sizeof( SD_DAEMON_STATE ) == 0x68 ? 1 : -1 ] ;

extern u_long		SD_DaemonHandle ;
extern SD_DAEMON_STATE	SD_DaemonState ;
extern ACT_VTABLE const	SD_DaemonVtable ;

typedef struct _SD_BGM_PLAY_TASK {
	ACT_NODE	node ;
	int			reserved40 ;
	int			play_status ;
	u_char		reserved48[ 8 ] ;
} SD_BGM_PLAY_TASK ;

typedef enum _SD_BGM_PLAYBACK {
	SD_BGM_STOPPED = 0,
	SD_BGM_PLAYING = 3,
	SD_BGM_PAUSED = 4
} SD_BGM_PLAYBACK ;

extern SD_BGM_PLAYBACK SD_BgmPlayback ;

#define SD_VOICE_CHANNEL_GROUPS			6
#define SD_VOICE_CHANNELS_PER_GROUP		8
#define SD_SOUND_DEF_COUNT					0x20

#define SD_SOUND_KEY_MASK			0xFFFU
#define SD_SOUND_PICKMODE_SHIFT		17
#define SD_SOUND_GROUP_SHIFT		18
#define SD_SOUND_GROUP_MASK			0x7U
#define SD_SOUND_DEFIDX_SHIFT		21
#define SD_SOUND_DEFIDX_MASK		0x7FU

#define SD_FLAG_SUPPRESS_POINT		0x00008000U
#define SD_FLAG_SUPPRESS_CONE		0x00010000U

#define SD_VOICE_RNG_MULT			0x5D588B65U
#define SD_COOLDOWN_TICKS_RANDOM	1800
#define SD_COOLDOWN_TICKS_ROUNDROBIN	2400

#define SD_CMD_VOICE_PLAY			0x43000000U
#define SD_CMD_VOICE_STOP			0x44000000U
#define SD_VOICE_ID_MASK			0x7FFU

#define SD_VOICE_FLAG_ACTIVE		0x8000

#define SD_PAN_MODE_2D				0x00
#define SD_PAN_MODE_CONE			0x01
#define SD_PAN_MODE_POINT			0x02

typedef struct _SD_SOUND_DEF {
	u_int	dist_near ;
	u_int	dist_far ;
	u_short	vol ;
	u_short	pan ;
	float	pitch ;
	u_char	priority ;
	u_char	flags ;
	u_short	reserved12 ;
} SD_SOUND_DEF ;

typedef struct _SD_VOICE_DEF {
	float	pitch ;
	u_short	vol ;
	u_short	pan ;
	u_int	dist_near ;
	u_int	dist_far ;
	u_char	flags ;
	u_char	priority ;
	u_short	reserved12 ;
} SD_VOICE_DEF ;

typedef struct _SD_VOICE_REQUEST {
	FVECTOR			pos ;
	FVECTOR			orient ;
	SD_VOICE_DEF	def ;
	u_char			reserved34[ 0x0c ] ;
} SD_VOICE_REQUEST ;

typedef struct _SD_VOICE_CHANNEL {
	u_short				flags ;
	u_short				aux ;
	u_short				hold ;
	u_short				vol ;
	u_short				pan ;
	u_short				reserved0a ;
	u_int				handle ;
	SD_VOICE_REQUEST	req ;
} SD_VOICE_CHANNEL ;

extern u_int			SD_NextVoiceHandle ;
extern u_int			random_seed ;

#define SD_LOAD_QUEUE_CAPACITY		8
#define SD_COOLDOWN_POOL_SIZE		24

#define SD_CMD_VOICE3D_START		0x43000000U
#define SD_CMD_VOICE3D_UPDATE		0x45000000U

typedef struct _SD_COOLDOWN_ENTRY {
	u_short	key ;
	u_short	ticks ;
	u_short	slot ;
} SD_COOLDOWN_ENTRY ;

typedef struct _SD_STATE {
	short				load_state ;
	short				reserved02 ;
	int					load_count ;
	short				voiceA_count ;
	short				voiceB_count ;
	short				load_queue[ SD_LOAD_QUEUE_CAPACITY ] ;
	u_char				group_used[ SD_VOICE_CHANNEL_GROUPS ] ;
	u_char				reserved22[ 0x0e ] ;
	SD_VOICE_CHANNEL	channels[ SD_VOICE_CHANNEL_GROUPS ][ SD_VOICE_CHANNELS_PER_GROUP ] ;
	SD_COOLDOWN_ENTRY	cooldownA[ SD_COOLDOWN_POOL_SIZE ] ;
	SD_COOLDOWN_ENTRY	cooldownB[ SD_COOLDOWN_POOL_SIZE ] ;
} SD_STATE ;

extern SD_STATE		SD_MainState ;

#define SD_VOXID_REGION_BIT	0x01000000U
#define SD_VOXID_OFFSET_MASK	0x00FFFFFFU
#define SD_VOX_CANCEL_MASK		0x01000290U


void SD_SetListener( ACT_NODE const *actor, FVECTOR const *position ) ;
FVECTOR const *SD_GetListenerPosition( void ) ;

#define SD_CMD_PCM_CD		0xCD000000U
#define SD_CMD_PCM_D1		0xD1000000U
#define SD_CMD_PCM_C8		0xC8000000U
#define SD_CMD_PCM_C3		0xC3000000U
#define SD_CMD_PCM_C4		0xC4000000U
#define SD_CMD_PCM_C5		0xC5000000U
#define SD_CMD_PCM_C6		0xC6000000U
#define SD_CMD_PCM_C9		0xC9000000U
#define SD_CMD_PCM_D4		0xD4000000U
#define SD_CMD_PCM_D5		0xD5000000U
#define SD_CMD_PCM_D2		0xD2000000U
#define SD_CMD_PCM_92		0x92000000U
#define SD_CMD_PCM_96		0x96000000U
#define SD_CMD_PCM_8A		0x8A000000U
#define SD_CMD_PCM_83		0x83000000U
#define SD_CMD_PCM_84		0x84000000U
#define SD_CMD_PCM_85		0x85000000U
#define SD_CMD_PCM_86		0x86000000U
#define SD_CMD_PCM_8B		0x8B000000U
#define SD_CMD_PCM_99		0x99000000U
#define SD_CMD_PCM_9A		0x9A000000U
#define SD_CMD_PCM_97		0x97000000U

typedef struct _SD_STREAM_HDR_A {
	u_char	reserved00[ 3 ] ;
	u_char	mono_flag ;
	u_char	reserved04[ 8 ] ;
	u_char	size[ 4 ] ;
	u_char	rate[ 4 ] ;
} SD_STREAM_HDR_A ;

typedef struct _SD_STREAM_HDR_B {
	u_char	reserved00[ 4 ] ;
	int		size ;
	u_char	reserved08[ 0x40 ] ;
	int		channels ;
} SD_STREAM_HDR_B ;

typedef struct _SD_STREAM_INFO {
	int		rate ;
	int		size ;
	int		channels ;
	int		duration ;
	u_char	reserved10[ 0x0c ] ;
} SD_STREAM_INFO ;

typedef struct _SD_PCM_DRIVER_TYPE {
	u_int	stream_type ;
	void	( *init )( int channel, void *payload ) ;
	void	( *shutdown )( int channel ) ;
	long	( *getStatus )( int channel ) ;
	void	( *start )( int channel ) ;
	void	( *pause )( int channel ) ;
	void	( *stop )( int channel, int mode ) ;
	void	( *setPanRange )( int channel, int lo, int hi ) ;
	int		( *getLevel )( int channel ) ;
	int		( *getRoom )( int channel ) ;
	int		( *getPlayPos )( int channel ) ;
	void	( *commit )( int channel, void *payload, u_int size ) ;
	void	( *fillHeader )( int channel, SD_STREAM_INFO *dst, void const *hdr ) ;
} SD_PCM_DRIVER_TYPE ;

typedef struct _SD_PCM_CTRL {
	u_int				tag ;
	SD_STREAM_CTRL		*owner ;
	u_long				handle ;
	void				( *tick )( struct _SD_PCM_CTRL *ctrl ) ;
	int					channel ;
	SD_PCM_DRIVER_TYPE	*type ;
	SD_STREAM_INFO		info ;
	SD_QUEUE			*queue ;
	void				*pending ;
	int					consumed ;
	int					limit ;
	int					more ;
	u_char				reserved4c[ 4 ] ;
} SD_PCM_CTRL ;

typedef struct _SD_PCM_DRIVER {
	ACT_NODE	node ;
	SD_PCM_CTRL	ctrl ;
} SD_PCM_DRIVER ;

extern SD_PCM_DRIVER_TYPE	SD_PcmDriverTypeTable[ 2 ] ;
extern SD_STREAM_DRIVER		SD_PcmStreamDriver ;

#define CHANK_TYPE_PCM		1U
#define SD_STREAM_TYPE_STV	0x00100001U
#define SD_STREAM_TYPE_MTA	0x00110001U

int			SD_FindPackOffset( u_int code ) ;
void		SD_RequestPack( u_int code ) ;
void		SD_QueueCallback( GMD_READ_STATUS *read ) ;
int			SD_QueueRefill( SD_QUEUE *queue ) ;
void		SD_QueueSetBuffer( SD_QUEUE *queue, void *base, u_int size ) ;
void		SD_QueueStart( SD_QUEUE *queue, int tag ) ;
int			SD_QueueAdvance( SD_QUEUE *queue ) ;
SD_QUEUE	*SD_QueuePoolAlloc( void ) ;
SD_QUEUE	*SD_QueueOpen( int tag, void *base, u_int size, u_long flags ) ;
void		SD_QueueClearBase( SD_QUEUE *queue ) ;
int			SD_QueueAdvanceSafe( SD_QUEUE *queue ) ;
u_int		*SD_QueueFindTag( SD_QUEUE *queue, u_int tag ) ;
void		SD_QueueReleaseTag( SD_QUEUE *queue, void *payload ) ;

void		SD_QueueFreeTag( SD_QUEUE *queue, void *payload ) ;
int			SD_QueuePopTag( SD_QUEUE *queue ) ;
int			SD_QueueTagValue( SD_QUEUE *queue, void *payload ) ;
void		SD_QueueClose( SD_QUEUE *queue ) ;
int			SD_QueueGetState( SD_QUEUE *queue ) ;
int			SD_QueueIsActive( void ) ;
int			SD_QueueStop( SD_QUEUE *queue ) ;
void		SD_AddRef( SD_QUEUE *queue ) ;
void		SD_Release( SD_QUEUE *queue ) ;
int			SD_GetRefCount( SD_QUEUE *queue ) ;

int			SD_AcquireStreamSlot( SD_STREAM *stream, int slot ) ;
int			SD_AcquireAnyStreamSlot( SD_STREAM *stream ) ;
SD_STREAM	*SD_LookupStreamById( int id ) ;
void		SD_ReleaseStreamSlotById( int id ) ;
void		SD_StreamDriverDispatch( SD_STREAM *stream, u_int tag ) ;
void		SD_StreamUpdateTimer( SD_STREAM *stream ) ;
void		SD_StreamSyncPauseFlag( SD_STREAM *stream ) ;
void		SD_StreamClose( SD_STREAM *stream, u_long flags ) ;
void		SD_StreamIdlePoll( SD_STREAM *stream ) ;
void		SD_StreamServiceTick( SD_STREAM *stream ) ;
void		SD_StreamStartDecode( SD_STREAM *stream ) ;
void		SD_StreamPollDispatch( SD_STREAM *stream ) ;
int			SD_StreamCreate( SD_STREAM *stream, int source, u_int bufSize, u_long mode, u_long flags ) ;
int			SD_StreamOpen( int source, u_int bufSize, u_long mode, u_long flags ) ;

SD_STREAM	*SD_GetActiveStream( int id ) ;
SD_STREAM_CTRL	*BP_GetStreamControl( int id ) ;
void		SD_InitStreamSystem( void ) ;
void		SD_InitStreamHeap( void ) ;
void		*SD_AllocStreamBuffer( u_int size ) ;
void		SD_FreeStreamBuffer( void *ptr, u_int size ) ;
long		SD_PlayVoxStream( u_long voxId, u_long flags ) ;
int			SD_GetStreamState( int id ) ;
void		SD_SetStreamParam( int id, u_short val ) ;
void		SD_StreamClearStopBit( int id ) ;
void		SD_StopStream( int id ) ;
void		SD_StreamNopA( int id ) ;
void		SD_StreamNopB( int id ) ;
int			SD_StreamNopAck( int id ) ;
void		SD_StopAllStreamsInternal( void ) ;

int			SD_CountActiveStreams( void ) ;
int			SD_GetStreamChannelHandler( int channel ) ;
void		SD_StreamNopC( int id ) ;
void		SD_SetStreamFlagsHi( int id, int bits ) ;
void		SD_AddStreamDriver( SD_STREAM_DRIVER *driver, u_int type ) ;
void		SD_RemoveStreamDriver( SD_STREAM_DRIVER *driver ) ;
void		SD_StopAllStreams( void ) ;
void		SD_StreamQueueCheckDone( SD_CAPTION_STREAM *obj ) ;

void		SD_InitCaptionCache( int count ) ;
void		SD_FreeCaptionCache( void ) ;
void		SD_ResetCaptionCacheState( void ) ;
int			SD_CaptionCacheFill( SD_CAPTION_STREAM *obj ) ;
void		*SD_CaptionCacheFetch( SD_CAPTION_STREAM *obj, long channel ) ;
int			SD_CaptionCachePopFront( SD_CAPTION_STREAM *obj, void *payload ) ;
int			SD_CaptionRingBufferSetup( SD_CAPTION_STREAM *obj, long size, long channel ) ;
void		SD_CaptionAdvance( SD_CAPTION_STREAM *obj, long channel ) ;
void		SD_CaptionStreamTick( SD_CAPTION_STREAM *obj ) ;

int			SD_VoiceLinkCheck( u_int *linkFields ) ;
void		SD_VoiceLinkRelease( SD_VOICE_LINK *link ) ;
long		SD_VoiceLinkInit( SD_VOICE_LINK *link, SD_STREAM_CTRL *ctrl, u_int tag ) ;
u_long		SD_VoiceLinkCreate( SD_STREAM_CTRL *ctrl, u_int tag ) ;
void		SD_VoiceLinkNotify( u_int *linkFields ) ;

SD_DAEMON	*SD_GetDaemon( void ) ;
u_long		SD_GetOrCreateDaemon( void ) ;
void		SD_InitDaemonObject( SD_DAEMON *daemon ) ;
void		SD_DestroyDaemonObject( SD_DAEMON *daemon, u_long flags ) ;
long		SD_DaemonPostInitStub( void ) ;
void		SD_InitVoiceDaemon( void ) ;
void		SD_StartSoundDaemon( void ) ;
void		SD_DaemonControl( int mode, long sentinel ) ;
void		SD_DaemonReset( void ) ;
void		SD_DaemonDestroy( void ) ;
int			SD_BgmStreamPlay( u_int voxId ) ;
void		SD_BgmStreamSetAT( u_int unused, int value ) ;
int			SD_BgmStreamGetStatus( void ) ;
void		SD_BgmStreamPause( void ) ;
void		SD_BgmStreamResume( void ) ;

void		SD_BgmStreamStop( void ) ;
long		SD_CreateBgmPlayTask( void ) ;
void		SD_DaemonCmd4( void ) ;
void		SD_DaemonCmd5( void ) ;
void		SD_DaemonCmd2( void ) ;
void		SD_DaemonCmd3( void ) ;
void		SD_DaemonCmd6( void ) ;
void		SD_DaemonCmd7( void ) ;
void		SD_ResetVoicesWait( void ) ;
void		SD_ResetVoices( void ) ;
void		SD_SetDaemonParam( u_int port, u_int value ) ;
int			SD_IsBusy( void ) ;
void		SD_WaitBusy( void ) ;
void		SD_StartDaemon( void ) ;
void		SD_ClearDaemonState( void ) ;
int			SD_AllocDaemonSlot( u_int tier ) ;
void		SD_FreeDaemonSlot( int slot ) ;

int			SD_Play( u_int sound_id ) ;
int			SD_PlayWithVolume( u_int sound_id, int unused, int volume ) ;
void		SD_PlaySound( u_int sound_id ) ;
int			SD_PlaySound2D( void *unused, u_int flags, void *userdata ) ;
void		SD_LoadSoundDef( SD_VOICE_REQUEST *req, u_int def_index ) ;
void		SD_ParseSoundDefs( void ) ;
int			SD_PlaySound3D( u_int sound_id, void *unused, void *aux, void *data ) ;
int			SD_Play3DObject( u_int sound_id, void *p2, void *p3, FVECTOR *position, FVECTOR *orientation ) ;
void		SD_Stop( u_int handle ) ;
u_int		SD_PickVoiceRandom( u_int key ) ;
u_int		SD_PickVoiceRoundRobin( u_int key ) ;
void		SD_AllocChannel( u_int handle, u_short vol, u_short pan, u_short aux, u_short flags, SD_VOICE_REQUEST *data ) ;
void		SD_UpdateVoiceTransform( u_int handle, FVECTOR const *position, FVECTOR const *orientation ) ;

void		SD_Update3D( SD_STATE *state ) ;
int			SD_ProcessLoadQueue( SD_STATE *state, int flush ) ;
void		SD_UpdateCooldownA( SD_STATE *state ) ;
void		SD_UpdateCooldownB( SD_STATE *state ) ;
void		SD_Update( void ) ;
int			SD_RequestLoad( void ) ;
int			SD_EnqueueLoad( short id, int flush ) ;
void		SD_Calc3DPositional( u_char *out_pan_vol, u_long flags, const SD_VOICE_REQUEST *req, const FMATRIX *invMtx ) ;

void				SD_ParseStreamHeaderA( int channel, SD_STREAM_INFO *dst, void const *hdr ) ;
void				SD_ParseStreamHeaderB( int channel, SD_STREAM_INFO *dst, void const *hdr ) ;
SD_PCM_DRIVER_TYPE	*SD_FindStreamDriverType( u_int stream_type ) ;
int					SD_StreamSdGetChannelNo( int chan ) ;
void				SD_StreamUpdateVolume( SD_PCM_CTRL *ctrl ) ;
void				SD_StreamDeadState( SD_PCM_CTRL *ctrl ) ;
void				SD_StreamDieWaitState( SD_PCM_CTRL *ctrl ) ;
void				SD_StreamSetDieState( SD_PCM_CTRL *ctrl ) ;
void				SD_StreamUpdateState( SD_PCM_CTRL *ctrl ) ;
void				SD_StreamStartState( SD_PCM_CTRL *ctrl ) ;
int					SD_StreamInitBuffer( SD_PCM_CTRL *ctrl ) ;
int					SD_InitStreamDriver( SD_PCM_DRIVER *drv, SD_STREAM_CTRL *owner, u_int stream_type, u_int channel ) ;
u_long				SD_NewStreamDriver( SD_STREAM_CTRL *ctrl, u_int type ) ;
void				SD_StreamPauseOn( void ) ;

void	SD_StreamPauseOff( void ) ;
void	SD_StreamPauseControl( int chan, int on ) ;
int		SD_InitSystem( void ) ;
int		SD_PcmStreamOpen( SD_QUEUE *queue, u_int stream_type ) ;
int		SD_PcmStreamIsActive( void ) ;
int		SD_PcmStreamUpdate( void ) ;
void	SD_PcmStreamClose( void ) ;
void	SD_BgmStop( void ) ;
void	SD_BgmPause( void ) ;

void	SD_SendCmdCD( int channel, void *buffer ) ;
void	SD_SendCmdD1( int channel ) ;
long	SD_SendCmdC8( int channel ) ;
void	SD_SendCmdC3( int channel ) ;
void	SD_SendCmdC4( int channel ) ;
void	SD_SendCmdC5( int channel, int mode ) ;
void	SD_SendCmdC6( int channel, int lo, int hi ) ;
int		SD_SendCmdC9( int channel ) ;
int		SD_SendCmdD4( int channel ) ;
int		SD_SendCmdD5( int channel ) ;
void	SD_SendCmdD2( int channel, void *buffer, u_int size ) ;
void	SD_SendCmd92( int channel, void *buffer ) ;
void	SD_SendCmd96( int channel ) ;
long	SD_SendCmd8A( int channel ) ;
void	SD_SendCmd83( int channel ) ;
void	SD_SendCmd84( int channel ) ;
void	SD_SendCmd85( int channel, int mode ) ;
void	SD_SendCmd86( int channel, int lo, int hi ) ;
int		SD_SendCmd8B( int channel ) ;
int		SD_SendCmd99( int channel ) ;
int		SD_SendCmd9A( int channel ) ;
void	SD_SendCmd97( int channel, void *buffer, u_int size ) ;

#endif
