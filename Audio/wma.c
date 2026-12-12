// Game-local decoder for stereo 44.1 kHz WMA2. Keep a continuous sample
// clock across ASF packets and drain delayed samples before forwarding EOS.
#include <gst/gst.h>
#include <libavcodec/avcodec.h>
#include <libavutil/mem.h>
#include <string.h>
typedef struct {
    GstElement parent;
    GstPad *in,*out;
    AVCodecContext *codec;
    GstCaps *caps;
    guint64 count,origin;
} MwtWma;
typedef GstElementClass MwtWmaClass;
G_DEFINE_TYPE(MwtWma,mwt_wma,GST_TYPE_ELEMENT)
static GstStaticPadTemplate input=GST_STATIC_PAD_TEMPLATE("sink",GST_PAD_SINK,GST_PAD_ALWAYS,
    GST_STATIC_CAPS("audio/x-wma,wmaversion=(int)2,rate=(int)44100,channels=(int)2"));
static GstStaticPadTemplate output=GST_STATIC_PAD_TEMPLATE("src",GST_PAD_SRC,GST_PAD_ALWAYS,
    GST_STATIC_CAPS("audio/x-raw,format=(string)F32LE,layout=(string)interleaved,rate=(int)44100,channels=(int)2"));
static gboolean reset_decoder(MwtWma *d){
    avcodec_free_context(&d->codec);
    d->count=0;
    d->origin=GST_CLOCK_TIME_NONE;
    if(!d->caps)return FALSE;
    const GstStructure *s=gst_caps_get_structure(d->caps,0);
    const GValue *value=gst_structure_get_value(s,"codec_data");
    int align=0,bitrate=0;
    if(!value || !GST_VALUE_HOLDS_BUFFER(value) ||
       !gst_structure_get_int(s,"block_align",&align) || align<1)return FALSE;
    GstBuffer *extra=gst_value_get_buffer(value);
    gsize len=gst_buffer_get_size(extra);
    if(len<6 || len>65536)return FALSE;
    const AVCodec *c=avcodec_find_decoder(AV_CODEC_ID_WMAV2);
    if(!c)return FALSE;
    AVCodecContext *ctx=avcodec_alloc_context3(c);
    if(!ctx)return FALSE;
    av_channel_layout_default(&ctx->ch_layout,2);
    gst_structure_get_int(s,"bitrate",&bitrate);
    ctx->bit_rate=bitrate;
    ctx->block_align=align;
    ctx->sample_rate=44100;
    ctx->bits_per_coded_sample=16;
    ctx->extradata_size=(int)len;
    ctx->extradata=av_mallocz(len+AV_INPUT_BUFFER_PADDING_SIZE);
    if(!ctx->extradata || gst_buffer_extract(extra,0,ctx->extradata,len)!=len ||
       avcodec_open2(ctx,c,NULL)<0){
        avcodec_free_context(&ctx);
        return FALSE;
    }
    d->codec=ctx;
    return TRUE;
}
static GstFlowReturn feed(MwtWma *d,AVPacket *pkt){
    if(!d->codec)return GST_FLOW_NOT_NEGOTIATED;
    int status=avcodec_send_packet(d->codec,pkt);
    if(status==AVERROR_EOF)return GST_FLOW_OK;
    if(status<0)return GST_FLOW_ERROR;
    AVFrame *frame=av_frame_alloc();
    if(!frame)return GST_FLOW_ERROR;
    GstFlowReturn result=GST_FLOW_OK;
    while((status=avcodec_receive_frame(d->codec,frame))==0){
        int n=frame->nb_samples;
        if(frame->format!=AV_SAMPLE_FMT_FLTP || frame->ch_layout.nb_channels!=2 ||
           frame->sample_rate!=44100 || n<=0 || n>441000){
            result=GST_FLOW_ERROR;break;
        }
        GstBuffer *buf=gst_buffer_new_allocate(NULL,(gsize)n*8,NULL);
        GstMapInfo map;
        if(!buf || !gst_buffer_map(buf,&map,GST_MAP_WRITE)){
            if(buf)gst_buffer_unref(buf);
            result=GST_FLOW_ERROR;break;
        }
        float *dst=(float *)map.data;
        const float *l=(float *)frame->data[0], *r=(float *)frame->data[1];
        for(int i=0;i<n;i++){dst[2*i]=l[i];dst[2*i+1]=r[i];}
        gst_buffer_unmap(buf,&map);
        if(!d->count)GST_BUFFER_FLAG_SET(buf,GST_BUFFER_FLAG_DISCONT);
        GST_BUFFER_PTS(buf)=d->origin+gst_util_uint64_scale(d->count,GST_SECOND,44100);
        d->count+=n;
        GST_BUFFER_DURATION(buf)=d->origin+gst_util_uint64_scale(d->count,GST_SECOND,44100)-GST_BUFFER_PTS(buf);
        av_frame_unref(frame);
        result=gst_pad_push(d->out,buf);
        if(result!=GST_FLOW_OK)break;
    }
    av_frame_free(&frame);
    if(status<0 && status!=AVERROR(EAGAIN) && status!=AVERROR_EOF)return GST_FLOW_ERROR;
    return result;
}
static GstFlowReturn chain(GstPad *pad,GstObject *parent,GstBuffer *buf){
    MwtWma *d=(MwtWma*)parent;
    if(!GST_CLOCK_TIME_IS_VALID(d->origin))d->origin=GST_BUFFER_PTS_IS_VALID(buf)?GST_BUFFER_PTS(buf):0;
    gsize n=gst_buffer_get_size(buf);
    GstFlowReturn result=GST_FLOW_ERROR;
    AVPacket *pkt=av_packet_alloc();
    if(pkt && n && n<=16777216 && !av_new_packet(pkt,(int)n) &&
       gst_buffer_extract(buf,0,pkt->data,n)==n)result=feed(d,pkt);
    av_packet_free(&pkt);
    gst_buffer_unref(buf);
    return result;
}
static gboolean event(GstPad *pad,GstObject *parent,GstEvent *e){
    MwtWma *d=(MwtWma*)parent;
    switch(GST_EVENT_TYPE(e)){
    case GST_EVENT_CAPS:{
        GstCaps *caps;
        gst_event_parse_caps(e,&caps);
        gst_caps_replace(&d->caps,caps);
        gst_event_unref(e);
        if(!reset_decoder(d))return FALSE;
        GstCaps *raw=gst_static_pad_template_get_caps(&output);
        gboolean ok=gst_pad_push_event(d->out,gst_event_new_caps(raw));
        gst_caps_unref(raw);
        return ok;
    }
    case GST_EVENT_FLUSH_STOP:
        // ASF preroll may decode one packet before a seek back to zero.
        // Recreate the decoder so delayed samples cannot leak across it.
        if(d->caps && !reset_decoder(d)){gst_event_unref(e);return FALSE;}
        break;
    case GST_EVENT_STREAM_GROUP_DONE:
    case GST_EVENT_EOS:
        if(d->codec && feed(d,NULL)==GST_FLOW_ERROR)GST_WARNING_OBJECT(d,"Could not drain audio");
        break;
    default:break;
    }
    return gst_pad_push_event(d->out,e);
}
static void cleanup(GObject *o){
    MwtWma *d=(MwtWma*)o;
    avcodec_free_context(&d->codec);
    gst_caps_replace(&d->caps,NULL);
    G_OBJECT_CLASS(mwt_wma_parent_class)->finalize(o);
}
static void mwt_wma_class_init(MwtWmaClass *c){
    G_OBJECT_CLASS(c)->finalize=cleanup;
    gst_element_class_set_static_metadata(c,"MWT WMA2 decoder","Codec/Decoder/Audio",
        "Decode stereo game sounds with FFmpeg","MWT Audio");
    gst_element_class_add_static_pad_template(c,&input);
    gst_element_class_add_static_pad_template(c,&output);
}
static void mwt_wma_init(MwtWma *d){
    static gint instances;
    int index=g_atomic_int_add(&instances,1)+1;
    if((index==1 || index%512==0) && g_getenv("MWT_WMA_LOG"))
        g_printerr("MWT WMA2 decoder opened %d streams\n",index);
    d->in=gst_pad_new_from_static_template(&input,"sink");
    d->out=gst_pad_new_from_static_template(&output,"src");
    gst_pad_set_chain_function(d->in,chain);
    gst_pad_set_event_function(d->in,event);
    gst_element_add_pad(GST_ELEMENT(d),d->in);
    gst_element_add_pad(GST_ELEMENT(d),d->out);
}
static gboolean register_decoder(GstPlugin *p){
    return gst_element_register(p,"mwtwmadec",GST_RANK_PRIMARY+100,mwt_wma_get_type());
}
#define PACKAGE "mwtaudio"
GST_PLUGIN_DEFINE(GST_VERSION_MAJOR,GST_VERSION_MINOR,mwtwma,"Game WMA2 decoder",register_decoder,"1.0","LGPL","MWT Audio","local")
